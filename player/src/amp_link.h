#pragma once
#include <atomic>
#include <chrono>
#include <deque>
#include <functional>
#include <sys/types.h>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "amp_protocol.h"
#include "ports.h"

// UART link to the amp. A reader thread parses incoming lines (state + message queue);
// the main loop drains messages and calls pump() to write queued sets/queries,
// at most one per min_gap.
class AmpLink : public AmpPort {
 public:
  // Open O_RDWR|O_NOCTTY; if it is a tty: raw, 115200, CLOCAL|CREAD, no flow control.
  // Returns -1 on failure.
  static int open_uart(const std::string& path);

  explicit AmpLink(int fd, std::chrono::milliseconds min_gap = std::chrono::milliseconds(50));
  ~AmpLink() override;
  AmpLink(const AmpLink&) = delete;
  AmpLink& operator=(const AmpLink&) = delete;

  void start();
  void stop();
  // True from start() until the reader thread exits (EOF/hard error on the UART, or stop()).
  bool alive() const { return alive_; }

  // CR/LF and other control chars in key/value are replaced by spaces.
  // A pending entry with the same key (and kind) is replaced in place.
  void send(std::string_view key, std::string_view value) override;
  void query(std::string_view key) override;
  AmpState state() const override;

  std::vector<AmpMessage> take_messages();
  // Writes at most one queued message per min_gap. A failed write requeues the message
  // (unless a newer value for the same key arrived) and is retried by a later pump().
  void pump(std::chrono::steady_clock::time_point now);

  // Test seam: replace ::write().
  using WriteFn = std::function<ssize_t(int, const void*, size_t)>;
  void set_write_fn(WriteFn fn) { write_fn_ = std::move(fn); }

 private:
  struct Pending {
    std::string key;
    std::string wire;
    bool is_query;
  };
  void enqueue(std::string key, std::string wire, bool is_query);
  void reader_loop();
  void apply(const AmpMessage& m);  // requires mu_ held
  bool write_all(const std::string& data, int* err);

  int fd_;
  std::chrono::milliseconds min_gap_;
  WriteFn write_fn_;
  bool write_failing_ = false;  // in a failure streak (log once)
  std::thread reader_;
  std::atomic<bool> running_{false};
  std::atomic<bool> alive_{false};

  mutable std::mutex mu_;
  AmpState state_;
  std::vector<AmpMessage> inbox_;
  std::deque<Pending> outq_;
  std::optional<std::chrono::steady_clock::time_point> last_write_;
};
