#include <sys/stat.h>
#include <syslog.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "app.h"
#include "cli.h"
#include "config.h"
#include "version.h"
#include "wav_pcm.h"
#ifdef __linux__
#include "alsa_pcm.h"
#endif

namespace {
std::atomic<bool> g_stop{false};
void on_signal(int) { g_stop = true; }

std::string hostname() {
  char buf[256] = {};
  if (gethostname(buf, sizeof buf - 1) != 0 || !buf[0]) return "sendspin-nad";
  return buf;
}

// mkdir -p, owner-only for directories we create.
bool make_dirs(const std::string& path) {
  for (size_t i = 1; i <= path.size(); ++i) {
    if (i != path.size() && path[i] != '/') continue;
    std::string p = path.substr(0, i);
    if (::mkdir(p.c_str(), 0700) != 0 && errno != EEXIST) return false;
  }
  struct stat st{};
  return ::stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
}  // namespace

int main(int argc, char** argv) {
  CliResult cli = parse_cli(std::vector<std::string>(argv, argv + argc));
  if (!cli.error.empty()) {
    std::fprintf(stderr, "sendspin-nad: %s\n%s", cli.error.c_str(), kUsage);
    return 2;
  }
  if (cli.version) {
    std::printf("sendspin-nad %s (sendspin-cpp %s)\n", SENDSPIN_NAD_VERSION, SENDSPIN_CPP_VERSION);
    return 0;
  }
  const CliOptions& o = cli.opts;
  openlog("sendspin-nad", LOG_PID | LOG_PERROR, LOG_DAEMON);

  std::string text;
  if (std::ifstream f(o.config_path); f) {
    std::stringstream ss;
    ss << f.rdbuf();
    text = ss.str();
  } else {
    app_log(LOG_WARNING, "no config at %s; using defaults", o.config_path.c_str());
  }
  Config cfg = parse_config(text, hostname());

  if (!make_dirs(o.state_dir)) {
    app_log(LOG_ERR, "cannot create state dir %s: %s", o.state_dir.c_str(), std::strerror(errno));
    return 1;
  }

  std::unique_ptr<PcmDevice> dev;
  if (o.sink == SinkKind::Wav) {
    dev = std::make_unique<WavPcm>(o.wav_path, /*realtime=*/true);  // paced like a DAC
  } else {
#ifdef __linux__
    dev = std::make_unique<AlsaPcm>("hw:0,0");
#else
    app_log(LOG_ERR, "--sink alsa is only available on Linux; use --sink wav:PATH");
    return 2;
#endif
  }

  std::unique_ptr<AmpLink> link;
  if (o.amp != "none") {
    int fd = AmpLink::open_uart(o.amp);
    if (fd < 0) {
      app_log(LOG_ERR, "cannot open amp UART %s: %s", o.amp.c_str(), std::strerror(errno));
      return 1;
    }
    link = std::make_unique<AmpLink>(fd);
  }

  struct sigaction sa{};
  sa.sa_handler = on_signal;
  sigemptyset(&sa.sa_mask);
  sigaction(SIGINT, &sa, nullptr);
  sigaction(SIGTERM, &sa, nullptr);
  std::signal(SIGPIPE, SIG_IGN);

  App app(o, cfg, std::move(dev), std::move(link));
  if (!app.start()) return 1;
  int rc = app.run(g_stop);
  app_log(rc == 0 ? LOG_INFO : LOG_ERR, "shutting down");
  app.shutdown();
  return rc;
}
