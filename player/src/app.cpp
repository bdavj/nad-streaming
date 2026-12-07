#include "app.h"

#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <syslog.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <thread>

#include "formats.h"
#include "version.h"
#include "volume_map.h"

using namespace std::chrono;

void app_log(int priority, const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsyslog(priority, fmt, ap);  // openlog(LOG_PERROR) in main also copies it to stderr
  va_end(ap);
}

bool HostNetworkProvider::is_network_ready() {
  if (ready_) return true;
  ifaddrs* list = nullptr;
  if (getifaddrs(&list) != 0) return false;
  for (ifaddrs* i = list; i; i = i->ifa_next) {
    if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET) continue;
    if ((i->ifa_flags & IFF_UP) && (i->ifa_flags & IFF_RUNNING) && !(i->ifa_flags & IFF_LOOPBACK)) {
      ready_ = true;
      break;
    }
  }
  freeifaddrs(list);
  return ready_;
}

namespace {
sendspin::SendspinClientConfig client_config(const Config& cfg) {
  sendspin::SendspinClientConfig c;
  c.name = cfg.name;
  c.product_name = "C368 MDC";
  c.manufacturer = "NAD (unofficial)";
  c.software_version = SENDSPIN_NAD_VERSION;
  return c;
}

std::optional<sendspin::SendspinControllerCommand> to_command(MediaAction a) {
  using C = sendspin::SendspinControllerCommand;
  switch (a) {
    case MediaAction::Play: return C::PLAY;
    case MediaAction::Pause: return C::PAUSE;
    case MediaAction::Next: return C::NEXT;
    case MediaAction::Previous: return C::PREVIOUS;
    case MediaAction::Stop: return C::STOP;
    case MediaAction::PlayPause: return std::nullopt;  // Policy resolves this to Play/Pause
  }
  return std::nullopt;
}
}  // namespace

App::App(CliOptions opts, Config cfg, std::unique_ptr<PcmDevice> dev, std::unique_ptr<AmpLink> link)
    : opts_(std::move(opts)),
      cfg_(std::move(cfg)),
      dev_(std::move(dev)),
      link_(std::move(link)),
      amp_(link_ ? static_cast<AmpPort&>(*link_) : static_cast<AmpPort&>(null_amp_)),
      display_(amp_),
      policy_(amp_, *this, display_, VolumeMap{cfg_.min_db, cfg_.max_db},
              minutes(cfg_.idle_off_min)),
      sink_(*dev_, [] { return sendspin::SendspinClient::now_us(); },
            [this](uint32_t frames, int64_t finish_us) {
              player_->notify_audio_played(frames, finish_us);
            }),
      persistence_(opts_.state_dir + "/state.json"),
      client_(std::make_unique<sendspin::SendspinClient>(client_config(cfg_))) {
  sendspin::SendspinClient::set_log_level(
      cfg_.log_level == "debug"  ? sendspin::LogLevel::DEBUG
      : cfg_.log_level == "info" ? sendspin::LogLevel::INFO
      : cfg_.log_level == "error" ? sendspin::LogLevel::ERROR
                                  : sendspin::LogLevel::WARN);
  client_->set_persistence_provider(&persistence_);
  client_->set_network_provider(&network_);
  client_->set_listener(static_cast<sendspin::SendspinClientListener*>(this));
  // Not persisted by the library: restore it on every boot, before start().
  client_->set_unpaired_access_enabled(cfg_.allow_unpaired);

  sendspin::PlayerRoleConfig pc;
  pc.audio_formats = build_formats(cfg_.formats);
  pc.fixed_delay_us = cfg_.delay_us;
  player_ = &client_->add_player(std::move(pc));
  player_->set_listener(static_cast<sendspin::PlayerRoleListener*>(this));
  player_->set_output_delay_adjustable(true);

  metadata_ = &client_->add_metadata();
  metadata_->set_listener(static_cast<sendspin::MetadataRoleListener*>(this));

  controller_ = &client_->add_controller();
  controller_->set_listener(static_cast<sendspin::ControllerRoleListener*>(this));
}

App::~App() { shutdown(); }

bool App::start() {
  if (link_) {
    link_->start();
    for (const char* k : {"Main.Power", "Main.Source", "Main.Volume", "Main.Mute"}) amp_.query(k);
  }
  if (!client_->start()) {
    app_log(LOG_ERR, "sendspin client failed to start");
    return false;
  }
  started_ = true;
  app_log(LOG_INFO, "sendspin-nad %s (sendspin-cpp %s) as \"%s\", client_id %s, unpaired %s",
          SENDSPIN_NAD_VERSION, SENDSPIN_CPP_VERSION, cfg_.name.c_str(),
          client_->client_id().c_str(), cfg_.allow_unpaired ? "allowed" : "refused");
  publish_pairing_token();
  return true;
}

void App::publish_pairing_token() {
  auto token = client_->client_pairing_token();
  if (!token) {
    app_log(LOG_WARNING, "no pairing token available");
    return;
  }
  const std::string tok(token->data(), token->size());
  const std::string path = opts_.state_dir + "/pairing-token";
  const std::string tmp = path + ".tmp";
  int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (fd < 0) {
    app_log(LOG_WARNING, "cannot write %s: %s", tmp.c_str(), std::strerror(errno));
    return;
  }
  const std::string line = tok + "\n";
  bool ok = ::fchmod(fd, 0600) == 0 &&
            ::write(fd, line.data(), line.size()) == static_cast<ssize_t>(line.size()) &&
            ::fsync(fd) == 0;
  ok = (::close(fd) == 0) && ok;
  if (!ok || std::rename(tmp.c_str(), path.c_str()) != 0) {
    app_log(LOG_WARNING, "cannot write %s: %s", path.c_str(), std::strerror(errno));
    ::unlink(tmp.c_str());
    return;
  }
  app_log(LOG_NOTICE, "pairing token written to %s", path.c_str());
}

int App::run(const std::atomic<bool>& stop) {
  auto next_progress = steady_clock::now();
  while (!stop.load()) {
    client_->loop();
    const auto now = steady_clock::now();
    if (link_) {
      if (!link_->alive()) {
        app_log(LOG_ERR, "amp link died; exiting so init restarts us");
        return 1;
      }
      for (const auto& m : link_->take_messages()) policy_.on_amp_message(m, now);
    }
    if (fmt_changed_.exchange(false)) apply_new_format();
    policy_.tick(now);
    if (policy_.streaming() && now >= next_progress) {
      display_.set_progress_ms(metadata_->get_track_progress_ms());
      next_progress = now + seconds(1);
    }
    if (link_) link_->pump(now);
    std::this_thread::sleep_for(milliseconds(20));
  }
  return 0;
}

void App::shutdown() {
  if (started_) {
    started_ = false;
    client_->stop();  // joins the sync thread: no more on_audio_output after this
  }
  sink_.stop();
  if (link_) link_->stop();
}

// ---- PlayerRoleListener -------------------------------------------------------------------

size_t App::on_audio_output(std::span<const uint8_t> pcm, const sendspin::AudioFormat& format,
                            uint32_t timeout_ms) {
  if (!sync_fmt_ || !(*sync_fmt_ == format)) {
    sync_fmt_ = format;
    {
      std::lock_guard<std::mutex> lk(fmt_mu_);
      new_fmt_ = format;
    }
    fmt_changed_ = true;
  }
  return sink_.write(pcm, format, timeout_ms);
}

void App::apply_new_format() {
  std::optional<sendspin::AudioFormat> f;
  {
    std::lock_guard<std::mutex> lk(fmt_mu_);
    f.swap(new_fmt_);
  }
  if (!f) return;
  // Codec and true depth come from the announced stream when it matches what is playing
  // (a 20-bit FLAC arrives in a 24-bit container).
  auto si = player_->stream_info();
  auto codec = si ? si->codec : sendspin::SendspinCodecFormat::PCM;
  uint8_t bits = (si && si->sample_rate == f->sample_rate) ? si->bit_depth : f->bits_per_sample;
  std::string q = quality_text(codec, f->sample_rate, bits);
  app_log(LOG_INFO, "audio: output %u Hz, %u-bit container, %u ch (%s)", f->sample_rate,
          f->bits_per_sample, f->channels, q.c_str());
  display_.set_quality(std::move(q));
}

void App::on_stream_start() {
  app_log(LOG_INFO, "stream start");
  policy_.on_stream_start(steady_clock::now());
}

void App::on_stream_end() {
  app_log(LOG_INFO, "stream end");
  policy_.on_stream_end(steady_clock::now());
  sink_.stop();
}

void App::on_volume_changed(uint8_t volume) { policy_.on_ma_volume(volume); }
void App::on_mute_changed(bool muted) { policy_.on_ma_muted(muted); }

// ---- MetadataRoleListener -----------------------------------------------------------------

void App::on_track_metadata(const sendspin::TrackMetadata& md) {
  TrackInfo t;
  t.title = std::string(md.title.value_or(""));
  t.artist = std::string(md.artist.value_or(""));
  t.album = std::string(md.album.value_or(""));
  if (md.progress) t.duration_ms = md.progress->track_duration;
  display_.set_track(t);
}

void App::on_metadata_clear() { display_.clear(); }

// ---- SendspinClientListener ---------------------------------------------------------------

void App::on_paired(std::string_view server_id) {
  app_log(LOG_NOTICE, "paired with server %.*s", static_cast<int>(server_id.size()),
          server_id.data());
}

void App::on_pairing_aborted(std::string_view server_id, sendspin::SendspinPairAbortReason r) {
  app_log(LOG_WARNING, "pairing with %.*s aborted (reason %d)", static_cast<int>(server_id.size()),
          server_id.data(), static_cast<int>(r));
}

// ---- ClientPort ---------------------------------------------------------------------------

void App::leave() {
  app_log(LOG_INFO, "amp left Sendspin: leaving the group");
  client_->leave();
}

void App::report_volume(uint8_t pct) { player_->update_volume(pct); }
void App::report_muted(bool muted) { player_->update_muted(muted); }

bool App::send_command(MediaAction a) {
  auto cmd = to_command(a);
  if (!cmd) return false;
  const auto& supported = controller_->get_controller_state().supported_commands;
  if (std::find(supported.begin(), supported.end(), *cmd) == supported.end()) {
    app_log(LOG_INFO, "remote: command %d not supported by server; ignored", static_cast<int>(*cmd));
    return false;
  }
  return controller_->send_command({.command = *cmd});
}
