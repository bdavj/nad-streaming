#pragma once
#include <sendspin/client.h>
#include <sendspin/controller_role.h>
#include <sendspin/metadata_role.h>
#include <sendspin/player_role.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

#include "amp_link.h"
#include "audio_sink.h"
#include "cli.h"
#include "config.h"
#include "display.h"
#include "file_persistence_provider.h"
#include "pcm_device.h"
#include "policy.h"
#include "ports.h"

// AmpPort for --amp none: accepts everything, knows nothing.
struct NullAmp : AmpPort {
  void send(std::string_view, std::string_view) override {}
  void query(std::string_view) override {}
  AmpState state() const override { return {}; }
};

// Ready once some non-loopback interface is up with an IPv4 address (then stays ready).
struct HostNetworkProvider : sendspin::SendspinNetworkProvider {
  bool is_network_ready() override;

 private:
  bool ready_ = false;
};

// Wires the sendspin-cpp client to the audio sink, the amp link, the display and the policy.
// All callbacks except on_audio_output run on the main-loop thread (the thread calling run()).
class App : sendspin::PlayerRoleListener,
            sendspin::MetadataRoleListener,
            sendspin::ControllerRoleListener,
            sendspin::SendspinClientListener,
            ClientPort {
 public:
  // link may be null (--amp none).
  App(CliOptions opts, Config cfg, std::unique_ptr<PcmDevice> dev, std::unique_ptr<AmpLink> link);
  ~App() override;
  App(const App&) = delete;
  App& operator=(const App&) = delete;

  bool start();
  // Runs the main loop until *stop is set (returns 0) or the amp link dies (returns 1).
  int run(const std::atomic<bool>& stop);
  void shutdown();  // idempotent

 private:
  // PlayerRoleListener
  size_t on_audio_output(std::span<const uint8_t> pcm, const sendspin::AudioFormat& format,
                         uint32_t timeout_ms) override;
  void on_stream_start() override;
  void on_stream_end() override;
  void on_volume_changed(uint8_t volume) override;
  void on_mute_changed(bool muted) override;
  // MetadataRoleListener
  void on_track_metadata(const sendspin::TrackMetadata& md) override;
  void on_metadata_clear() override;
  // SendspinClientListener
  void on_paired(std::string_view server_id) override;
  void on_pairing_aborted(std::string_view server_id, sendspin::SendspinPairAbortReason r) override;
  // ClientPort
  void leave() override;
  void report_volume(uint8_t pct) override;
  void report_muted(bool muted) override;
  bool send_command(MediaAction a) override;

  void publish_pairing_token();
  void apply_new_format();

  CliOptions opts_;
  Config cfg_;
  std::unique_ptr<PcmDevice> dev_;
  std::unique_ptr<AmpLink> link_;
  NullAmp null_amp_;
  AmpPort& amp_;
  Display display_;
  Policy policy_;
  AudioSink sink_;
  sendspin::FilePersistenceProvider persistence_;
  HostNetworkProvider network_;
  // Declared last: destroyed first, while everything its callbacks touch still exists.
  std::unique_ptr<sendspin::SendspinClient> client_;
  sendspin::PlayerRole* player_ = nullptr;
  sendspin::MetadataRole* metadata_ = nullptr;
  sendspin::ControllerRole* controller_ = nullptr;

  // Format seen by on_audio_output (sync thread only), and the change handed to the main loop.
  std::optional<sendspin::AudioFormat> sync_fmt_;
  std::mutex fmt_mu_;
  std::optional<sendspin::AudioFormat> new_fmt_;  // guarded by fmt_mu_
  std::atomic<bool> fmt_changed_{false};

  bool started_ = false;
};

// Logs to syslog and stderr.
void app_log(int priority, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
