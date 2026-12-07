# Sendspin Player (`sendspin-nad`) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A C++20 daemon, `sendspin-nad`, built on sendspin-cpp v0.10.0, runs on the NAD C390 card. It plays Sendspin audio at native rates to ALSA `hw:0,0` and drives the amp over `/dev/ttymxc1`: power, input, volume, display text and remote buttons.

**Architecture:**
- One process. Small, unit-tested modules sit behind narrow interfaces:
  - `AmpProtocol`: pure parsing and formatting
  - `AmpLink`: UART I/O
  - `VolumeMap`
  - `Display`
  - `Policy`: the state machine
  - `AudioSink` over a `PcmDevice`: ALSA, or WAV for host tests
- `main` wires them to `sendspin::SendspinClient`.
- Everything except `AlsaPcm` builds and tests natively on macOS and Linux.
- It's packaged as a Buildroot package in this external tree.

**Tech Stack:** C++20, CMake ≥ 3.16, sendspin-cpp v0.10.0 (FetchContent), GoogleTest v1.15.2, alsa-lib, Buildroot 2025.02.x (GCC 13, glibc), avahi-daemon.

**Spec:** `docs/superpowers/specs/2026-12-07-sendspin-player-design.md`. Read it first; this plan argues from it.

## Global Constraints

**Repo and dependencies**
- Repo root is `nad-sendspin-os/`. The new code lives in `player/`, and the Buildroot package in `package/sendspin-nad/`.
- Pin sendspin-cpp `GIT_TAG v0.10.0`. Use only the non-deprecated APIs: `on_audio_output`, `on_track_metadata`.
- Roles: player, metadata, controller. Artwork, colour, visualizer, source and Opus are OFF.

**Amp link**
- UART `/dev/ttymxc1`, 115200 8N1 raw. Send `\r<Key>=<Value>\r`; query with `\r<Key>?\r`. The MDC input is `Main.Source=9`.

**Audio formats**
- ALSA `hw:0,0` accepts only `S16_LE` and `S24_LE` (24 bits in a 32-bit container), 2 channels, 32–192 kHz.
- The library's `bits_per_sample == 24` means packed 3-byte LE.
- Advertised formats, in priority order: FLAC, then PCM, × 24 then 16 bits, × {44100, 48000, 88200, 96000, 176400, 192000}, 2 channels.

**Config:** `/etc/sendspin-nad.conf`, key=value. Defaults:
- `name`=hostname
- `idle_off_min`=10
- `min_db`=-70
- `max_db`=-20
- `allow_unpaired`=1
- `delay_us`=0
- `formats`=all

**State and threads**
- State lives in `/var/lib/sendspin-nad/state.json` (0600, atomic write). The pairing token goes to `/var/lib/sendspin-nad/pairing-token`.
- `on_audio_output` runs on the library's sync-task thread. Every other library callback runs on the main-loop thread.
- `Policy`, `Display` and the `AmpLink` send queue are touched only from the main loop. AmpLink's reader thread hands messages over through a mutex-protected queue, which the main loop drains.

**Safety**
- Never write outside `/var/data/sendspin` on the card. Never `saveenv`.
- Commits use the noreply author already set in the repo's git config.

## Review Focus

1. **Text injection.** A track title containing `\r` or `\n` (say `"x\rMain.Power=Off"`) must never reach the UART as a command. Control characters are replaced with spaces. → Task 2 test `AmpProtocol.SanitizeStripsControlChars`.
2. **Mid-stream rate change** (a 44.1 kHz track, then a 96 kHz track). Frames of the old format are written before the device reopens, the reopen happens once, and no frames are lost or reported twice. → Task 4 test `AudioSink.ReopensOnceOnFormatChange`.
3. **Slow amp power-up.** The amp reports `Main.Power=On` 3 s after we ask, or never. `Main.Source=9` goes out after the report, or 5 s after asking, whichever comes first, and is sent exactly once. → Task 6 tests `Policy.SelectsSourceAfterPowerReport` and `Policy.SelectsSourceAfterDeadline`.
4. **Volume echo and the knob outside the mapped range.** When MA sets 50 %, the amp's echo must not be reported back as a change. When the knob goes to −10 dB (above `max_db`), report 100 and don't fight the user. → Task 2 `VolumeMap.ClampsOutsideRange`; Task 6 `Policy.NoVolumeEchoToMa`.
5. **UART framing.** Messages split across reads, `\n` instead of `\r`, empty lines, lines without `=`. → Task 2 `LineSplitter.HandlesSplitReadsAndJunk`.

---

## File Structure

```
player/
  CMakeLists.txt            # FetchContent sendspin-cpp + gtest; targets sendspin-nad, player_tests
  src/
    config.{h,cpp}          # Config struct + parse_config()
    amp_protocol.{h,cpp}    # AmpMessage, LineSplitter, format_set/query, sanitize_text, parse_media_action
    volume_map.{h,cpp}      # VolumeMap
    amp_link.{h,cpp}        # AmpLink (fd, reader thread, coalescing send queue, AmpState)
    ports.h                 # AmpPort, ClientPort interfaces; AmpState; MediaAction
    display.{h,cpp}         # Display, quality_text()
    policy.{h,cpp}          # Policy state machine
    sample_convert.{h,cpp}  # s24 packed -> S24_LE 32
    pcm_device.h            # PcmDevice interface, PcmFormat
    alsa_pcm.{h,cpp}        # AlsaPcm (Linux only, alsa-lib)
    wav_pcm.{h,cpp}         # WavPcm (host testing)
    audio_sink.{h,cpp}      # AudioSink
    app.{h,cpp}             # wires SendspinClient listeners <-> modules
    main.cpp                # args, config, signals, loop
    version.h.in
  vendor/file_persistence_provider.{h,cpp}   # copied from the old bridge (Apache-2.0 header kept)
  tests/test_*.cpp
package/sendspin-nad/{Config.in,sendspin-nad.mk}
board/nad-c390/overlay/etc/{inittab,sendspin-nad.conf,avahi/services/sendspin.service}
tools/measure/{uart-log.sh,quality-probe.sh,rate-check.sh}
```

`Config.in` and `external.mk` at the repo root source the new package.

---

### Task 1: Milestone-1 measurements on the card (needs the owner)

> **Status 2026-12-07:** the rate check is done; all six rates are exact (see `docs/HARDWARE.md`). The owner skipped the button and display probes. The media-action table comes from NAD's documentation, and the remaining facts are confirmed in Task 9. Implementers: skip this task.

This task produces facts, not product code. Tasks 2–6 don't wait for it: they use the defaults below, and Task 9 applies the results.

**Files:**
- Create: `tools/measure/uart-log.sh`, `tools/measure/quality-probe.sh`, `tools/measure/rate-check.sh`
- Modify: `docs/HARDWARE.md` (add a "Measured" section)

**Interfaces:**
- Produces:
  - the `Media.Action` value table (used by `parse_media_action` in Task 2)
  - `UI.Quality` text (`quality_text` in Task 5)
  - the max display field length (`Display` `max_field_bytes`, default 64)
  - whether UTF-8 displays correctly
  - whether 88.2 and 176.4 kHz run at the right speed

- [ ] **Step 1:** Prerequisites: the card is booted into our system (`docs/BOOT.md`), root SSH works, and the amp is on source 9.
- [ ] **Step 2: Write `uart-log.sh <card-ip>`.** Over SSH, it sets `stty -F /dev/ttymxc1 115200 raw -echo` and streams `cat /dev/ttymxc1 | tr '\r' '\n'` to stdout with timestamps (`while read l; do echo "$(date +%T) $l"; done`).
- [ ] **Step 3: Capture remote buttons with the owner.** Run it, and have the owner press each of these in turn, saying which: play, pause, play/pause, next, previous, stop, volume up and down, mute, standby, and an input change to CD and back. Do this on the NAD remote and the front panel.
  - Expected: one or more `Media.Action=…`, `Main.Volume=…`, `Main.Mute=…`, `Main.Power=…` or `Main.Source=…` lines per press.
  - Record the table in `docs/HARDWARE.md`.
- [ ] **Step 4: Write and run `quality-probe.sh <card-ip>`.** It sends, 4 s apart:
  - `UI.Title=Beyoncé – Déjà Vu` (UTF-8)
  - a 120-character title
  - `UI.Quality=` with each of `160000`, `96000`, `FLAC 24/96`, `24/96`, `Hi-Res`
  
  The owner reports what the display shows for each. Record it.
- [ ] **Step 5: Write and run `rate-check.sh <card-ip>`.** For 88200 and 176400 Hz, S24_LE: run `speaker-test -D hw:0,0 -c2 -F S24_LE -t sine -l 3` and compare elapsed wall time with frames ÷ rate, using `/proc/asound/card0/pcm0p/sub0/status` `hw_ptr` read at the start and end of a 60 s `aplay -D hw:0,0 -r R -f S24_LE -c2 /dev/zero` (killed by `timeout 60`).
  - Expected: drift under 0.1 %. Record it. If it's worse, Task 9 removes that rate from `formats`.
- [ ] **Step 6: Commit** `tools/measure/` and `docs/HARDWARE.md`: "Record remote, display and rate measurements".

---

### Task 2: Player project skeleton, config, amp protocol, volume map

**Files:**
- Create:
  - `player/CMakeLists.txt`
  - `player/src/version.h.in`
  - `player/src/config.{h,cpp}`
  - `player/src/amp_protocol.{h,cpp}`
  - `player/src/volume_map.{h,cpp}`
  - `player/src/ports.h`
  - `player/vendor/file_persistence_provider.{h,cpp}`: copy from `../nad-airplay/.claude/worktrees/sendspin/bridge/vendor/`, which is the same code as sendspin-cpp `examples/common/`. Keep the Apache-2.0 headers.
- Tests: `player/tests/test_config.cpp`, `player/tests/test_amp_protocol.cpp`, `player/tests/test_volume_map.cpp`

**Interfaces (Produces):**

```cpp
// ports.h
enum class MediaAction { Play, Pause, PlayPause, Next, Previous, Stop };
struct AmpState { std::optional<bool> power; std::optional<int> source;
                  std::optional<double> volume_db; std::optional<bool> muted; };
struct AmpPort {            // implemented by AmpLink (Task 3) and test fakes
  virtual ~AmpPort() = default;
  virtual void send(std::string_view key, std::string_view value) = 0;
  virtual void query(std::string_view key) = 0;
  virtual AmpState state() const = 0;
};
struct ClientPort {         // implemented in app.cpp (Task 7) and test fakes
  virtual ~ClientPort() = default;
  virtual void leave() = 0;
  virtual void report_volume(uint8_t pct) = 0;
  virtual void report_muted(bool muted) = 0;
  virtual bool send_command(MediaAction a) = 0;   // false if not supported by server
};
// amp_protocol.h
struct AmpMessage { std::string key, value; };
class LineSplitter { public: std::vector<AmpMessage> feed(std::string_view bytes); };
std::string format_set(std::string_view key, std::string_view value);   // "\rK=V\r"
std::string format_query(std::string_view key);                         // "\rK?\r"
std::string sanitize_text(std::string_view utf8, size_t max_bytes);      // ctrl chars -> ' ', cut at UTF-8 boundary
std::optional<MediaAction> parse_media_action(std::string_view value);
// volume_map.h
struct VolumeMap { double min_db{-70}, max_db{-20};
  double to_db(uint8_t pct) const;    // linear, rounded to 0.5 dB
  uint8_t to_pct(double db) const; }; // inverse, rounded, clamped 0..100
// config.h
struct Config { std::string name; int idle_off_min{10}; double min_db{-70}, max_db{-20};
  bool allow_unpaired{true}; int32_t delay_us{0}; std::string formats{"all"}; };
Config parse_config(std::string_view text, std::string default_name);  // unknown keys ignored, '#' comments
```

- [ ] **Step 1: Write `player/CMakeLists.txt`.** Model it on the old bridge's `CMakeLists.txt` (same FetchContent block for sendspin-cpp v0.10.0 and googletest v1.15.2).
  - Roles: player, metadata and controller ON. Artwork OFF.
  - Option `NAD_BUILD_TESTS`, default ON at top level.
  - Library target `nadcore` holds every `src/*.cpp` except `main.cpp` and `alsa_pcm.cpp`.
  - `alsa_pcm.cpp` is added only `if(CMAKE_SYSTEM_NAME STREQUAL "Linux")` and linked with `ALSA::ALSA`.
  - `sendspin-nad` = `main.cpp` + `nadcore`.
  - `player_tests` = `tests/*.cpp` + `nadcore` + `GTest::gtest_main`.
- [ ] **Step 2: Write the failing tests:**

```cpp
TEST(LineSplitter, HandlesSplitReadsAndJunk) {
  LineSplitter s;
  EXPECT_TRUE(s.feed("\rMain.Pow").empty());
  auto a = s.feed("er=On\r\r\nMain.Volume=-56.0\nnoequals\r");
  ASSERT_EQ(a.size(), 2u);
  EXPECT_EQ(a[0].key, "Main.Power"); EXPECT_EQ(a[0].value, "On");
  EXPECT_EQ(a[1].key, "Main.Volume"); EXPECT_EQ(a[1].value, "-56.0");
}
TEST(AmpProtocol, Formats) {
  EXPECT_EQ(format_set("Main.Source", "9"), "\rMain.Source=9\r");
  EXPECT_EQ(format_query("Main.Power"), "\rMain.Power?\r");
}
TEST(AmpProtocol, SanitizeStripsControlChars) {
  EXPECT_EQ(sanitize_text("x\rMain.Power=Off\n", 64), "x Main.Power=Off ");
}
TEST(AmpProtocol, SanitizeCutsAtUtf8Boundary) {
  EXPECT_EQ(sanitize_text("ab\xC3\xA9", 3), "ab");   // é is 2 bytes
}
TEST(AmpProtocol, MediaActions) {
  EXPECT_EQ(parse_media_action("SkipForward"), MediaAction::Next);
  EXPECT_FALSE(parse_media_action("Bogus").has_value());
}
TEST(VolumeMap, Linear) { VolumeMap m; EXPECT_DOUBLE_EQ(m.to_db(0), -70); EXPECT_DOUBLE_EQ(m.to_db(100), -20);
  EXPECT_DOUBLE_EQ(m.to_db(50), -45); EXPECT_EQ(m.to_pct(-45.0), 50); }
TEST(VolumeMap, ClampsOutsideRange) { VolumeMap m; EXPECT_EQ(m.to_pct(-10), 100); EXPECT_EQ(m.to_pct(-90), 0); }
TEST(Config, ParsesAndDefaults) {
  auto c = parse_config("# c\nname=Living Room\nidle_off_min=5\nbogus=1\nallow_unpaired=0\n", "host");
  EXPECT_EQ(c.name, "Living Room"); EXPECT_EQ(c.idle_off_min, 5); EXPECT_FALSE(c.allow_unpaired);
  EXPECT_EQ(parse_config("", "host").name, "host");
}
```

- [ ] **Step 3: Run the tests and see them fail.** `cmake -S player -B player/build && cmake --build player/build -j && ctest --test-dir player/build`. Expected: build errors or test failures.
- [ ] **Step 4: Implement** `config.cpp`, `amp_protocol.cpp` and `volume_map.cpp`. `parse_media_action` table: `SkipForward`→Next. Add the rest from Task 1's table when it lands. Until then, add `SkipBack`→Previous, `Play`→Play, `Pause`→Pause and `Stop`→Stop (from the owner, per NAD docs; Task 1 confirms on the real remote).
- [ ] **Step 5: Run `ctest --test-dir player/build`.** Expected: all pass.
- [ ] **Step 6: Commit** with "player: skeleton, config, amp protocol, volume map". Add `player/build/` to `.gitignore`.

---

### Task 3: AmpLink (UART I/O)

**Files:**
- Create: `player/src/amp_link.{h,cpp}`
- Test: `player/tests/test_amp_link.cpp`

**Interfaces:**
- Consumes: `AmpMessage`, `LineSplitter`, `format_set`/`format_query`, `AmpPort`, `AmpState` (Task 2).
- Produces:

```cpp
class AmpLink : public AmpPort {
 public:
  static int open_uart(const std::string& path);      // open O_RDWR|O_NOCTTY; if isatty: cfmakeraw, 115200, CLOCAL|CREAD, no CRTSCTS
  explicit AmpLink(int fd, std::chrono::milliseconds min_gap = std::chrono::milliseconds(50)); // owns fd
  void start();   // reader thread
  void stop();    // joins
  void send(std::string_view key, std::string_view value) override;  // enqueue; same key already queued -> replace value in place
  void query(std::string_view key) override;
  AmpState state() const override;                    // updated by reader from Main.Power/Source/Volume/Mute
  std::vector<AmpMessage> take_messages();            // main loop drains received messages
  void pump(std::chrono::steady_clock::time_point now); // main loop: write at most one queued message per min_gap
};
```

- [ ] **Step 1: Write the failing tests.** Use `openpty()` for an fd pair: AmpLink gets the master, and the test reads and writes the slave.
  - `AmpLink.ParsesStateFromAmp`: write `"\rMain.Power=On\r\rMain.Source=9\r\rMain.Volume=-56.0\r\rMain.Mute=Off\r"` to the slave, then poll `state()` for up to 1 s. Expect power true, source 9, volume_db −56.0, muted false, and `take_messages().size() == 4`.
  - `AmpLink.CoalescesAndOrders`: `send("Main.Power","On")`, `send("UI.Title","a")`, `send("UI.Title","b")`, then `pump(t)` three times with `t` stepping 50 ms. The slave reads exactly `"\rMain.Power=On\r\rUI.Title=b\r"`.
  - `AmpLink.RateLimited`: two sends, then `pump(t)` and `pump(t+10ms)`. Only one message is written.
- [ ] **Step 2:** Run `ctest -R AmpLink`. Expected: FAIL.
- [ ] **Step 3: Implement.** The reader thread uses `poll()` with a 200 ms timeout so `stop()` can exit. State and the message queue are behind one mutex. `pump` uses `write()` and retries on `EAGAIN`.
- [ ] **Step 4:** Run `ctest -R AmpLink`. Expected: PASS.
- [ ] **Step 5: Commit** with "player: AmpLink UART I/O".

---

### Task 4: Audio output (`AudioSink`, `PcmDevice`, sample conversion, ALSA and WAV)

**Files:**
- Create: `player/src/{pcm_device.h, sample_convert.{h,cpp}, audio_sink.{h,cpp}, wav_pcm.{h,cpp}, alsa_pcm.{h,cpp}}`
- Test: `player/tests/test_sample_convert.cpp`, `player/tests/test_audio_sink.cpp`

**Interfaces (Produces):**

```cpp
enum class PcmFormat { S16_LE, S24_LE };  // S24_LE = 24 bits in int32 container
struct PcmDevice {
  virtual ~PcmDevice() = default;
  virtual bool open(uint32_t rate, PcmFormat fmt) = 0;     // 2 channels
  virtual void close() = 0;                                 // drop pending
  virtual void drain() = 0;                                 // play out pending, then stop
  virtual bool is_open() const = 0;
  virtual long write(const void* frames, size_t n, int timeout_ms) = 0; // frames written, or -errno (-EPIPE underrun)
  virtual long delay_frames() = 0;                          // frames queued ahead of the DAC
  virtual bool recover(long err) = 0;                       // re-prepare after -EPIPE
};
void s24_packed_to_s24le32(std::span<const uint8_t> in, std::vector<int32_t>& out); // 3 bytes LE -> sign-extended int32 in low 24 bits
class AudioSink {
 public:
  AudioSink(PcmDevice& dev, std::function<int64_t()> now_us,
            std::function<void(uint32_t frames, int64_t finish_us)> notify);
  size_t write(std::span<const uint8_t> pcm, const sendspin::AudioFormat& fmt, uint32_t timeout_ms); // returns bytes consumed
  void stop();   // stream ended: drain() and close
};
class WavPcm : public PcmDevice { public: explicit WavPcm(std::string path); /* writes RIFF, paces nothing, delay 0 */ };
class AlsaPcm : public PcmDevice { public: explicit AlsaPcm(std::string dev = "hw:0,0"); };
```

- [ ] **Step 1: Write the failing tests.** Use a `FakePcm` that records calls (`open(rate,fmt)`, write sizes, `close`/`drain`), with a scriptable `delay_frames()` and a scriptable `-EPIPE` on the n-th write.
  - `SampleConvert.PackedToS24`: bytes `{0x01,0x02,0x03, 0xFF,0xFF,0xFF}` give `{0x030201, -1}`.
  - `AudioSink.OpensWithFormat`: write 16-bit at 44100. Expect `open(44100, S16_LE)` once.
  - `AudioSink.ReopensOnceOnFormatChange`: three writes at 44100/16, then one at 96000/24, then one more at 96000/24. Expect `drain()` before the second `open(96000,S24_LE)`, exactly two opens in total, and the total frames written equal to the frames sent.
  - `AudioSink.NotifiesFinishTime`: `now_us`=1'000'000 and `delay_frames()`=4410 after a 441-frame write at 44100. Expect `notify(441, 1'100'000)`.
  - `AudioSink.RecoversFromUnderrun`: the second write returns `-EPIPE`. Expect `recover()` to be called, the write retried, and the bytes reported consumed.
  - `AudioSink.RejectsUnsupportedDepth`: 32-bit input. Nothing is opened, the function returns `pcm.size()` (dropped), and an error is logged once.
- [ ] **Step 2:** Run `ctest -R 'AudioSink|SampleConvert'`. Expected: FAIL.
- [ ] **Step 3: Implement.** 24-bit input is converted to an `int32_t` buffer, then written as S24_LE. `write` gives up when `timeout_ms` runs out and returns the bytes written so far.
  - Write `AlsaPcm` with `snd_pcm_set_params`-style setup: interleaved, about 150 ms buffer, 4 periods.
  - `delay_frames()` comes from `snd_pcm_delay`, and `recover` from `snd_pcm_recover(err, 1)`.
  - Use `examples/common/portaudio_sink.cpp` in sendspin-cpp as the reference for library expectations.
- [ ] **Step 4:** Run `ctest`. Expected: PASS. Then build in the Linux container (Task 8's build will confirm `alsa_pcm.cpp` compiles).
- [ ] **Step 5: Commit** with "player: audio sink with native-rate ALSA output".

---

### Task 5: Display

**Files:**
- Create: `player/src/display.{h,cpp}`
- Test: `player/tests/test_display.cpp`

**Interfaces:**
- Consumes: `AmpPort`, `sanitize_text` (Task 2).
- Produces:

```cpp
struct TrackInfo { std::string title, artist, album; std::optional<uint32_t> duration_ms; };
std::string quality_text(sendspin::SendspinCodecFormat codec, uint32_t rate, uint8_t bits); // default "FLAC 24/96", "PCM 16/44.1"; Task 1 may change
class Display {
 public:
  Display(AmpPort& amp, size_t max_field_bytes = 64);
  void set_enabled(bool on);            // false: send nothing; true: refresh()
  void set_track(const TrackInfo& t);   // UI.Title, UI.Artist, UI.Album, UI.TotalTime (s, -1 unknown)
  void set_playing(bool playing);       // UI.PlayState=Play|Pause
  void set_progress_ms(uint32_t ms);    // UI.PlayTime=<s>, only when the whole second changes
  void set_quality(std::string text);   // UI.Quality
  void clear();                         // blank title/artist/album, TotalTime -1, PlayTime 0
  void refresh();                       // resend everything current
};
```

- [ ] **Step 1: Write the failing tests** with a `FakeAmp : AmpPort` that records sends.
  - `Display.SendsTrack`: `set_track({"T","A","Al",184500})` sends `UI.Title=T`, `UI.Artist=A`, `UI.Album=Al`, `UI.TotalTime=184`.
  - `Display.ProgressOncePerSecond`: `set_progress_ms(1000)`, `(1500)`, `(2000)` send `UI.PlayTime=1` and `UI.PlayTime=2` only.
  - `Display.DisabledSendsNothingThenRefreshes`: `set_enabled(false)`, `set_track(...)`: zero sends. `set_enabled(true)`: the track fields are sent.
  - `Display.SanitizesAndTruncates`: a title of 100 × `'a'` plus `"\r"` is sent as 64 × `'a'`.
  - `Display.QualityText`: `quality_text(FLAC,96000,24)=="FLAC 24/96"` and `quality_text(PCM,44100,16)=="PCM 16/44.1"`.
- [ ] **Step 2:** Run `ctest -R Display`. Expected: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4:** Run `ctest -R Display`. Expected: PASS.
- [ ] **Step 5: Commit** with "player: amp display".

---

### Task 6: Policy (power, input, idle-off, leave, volume, remote)

**Files:**
- Create: `player/src/policy.{h,cpp}`
- Test: `player/tests/test_policy.cpp`

**Interfaces:**
- Consumes: `AmpPort`, `ClientPort`, `AmpMessage`, `VolumeMap`, `MediaAction`, `parse_media_action` (Task 2); `Display` (Task 5).
- Produces:

```cpp
using Clock = std::chrono::steady_clock;
class Policy {
 public:
  Policy(AmpPort& amp, ClientPort& client, Display& display, VolumeMap vm, std::chrono::minutes idle_off);
  void on_stream_start(Clock::time_point now);   // idempotent while streaming (format updates)
  void on_stream_end(Clock::time_point now);
  void on_ma_volume(uint8_t pct);
  void on_ma_muted(bool muted);
  void on_amp_message(const AmpMessage& m, Clock::time_point now);
  void tick(Clock::time_point now);              // call >= 1 Hz from main loop
  bool streaming() const;
};
```

These are the rules from the spec. Each one is a test, named in brackets.

- **Stream start, from no stream** [`PowersOnAndSelects`]:
  - If power isn't on: send `Main.Power=On`, then send `Main.Source=9` once the amp reports `Main.Power=On` [`SelectsSourceAfterPowerReport`] or 5 s have passed [`SelectsSourceAfterDeadline`]. Exactly once.
  - If power is already on and source ≠ 9: send `Main.Source=9` at once.
  - If already on and on 9: send nothing.
  - In every case, cancel the idle timer, enable the display and `set_playing(true)`.
- **A second stream start while streaming** sends nothing [`FormatUpdateNoResend`].
- **Stream end:**
  - `set_playing(false)` and start the idle timer.
  - At `idle_off`, if power is on and source is 9, send `Main.Power=Off` [`IdleOffAfterTimeout`]. If source ≠ 9, send nothing [`IdleOffSkipsOtherSource`].
  - A stream start before the timeout cancels it [`ResumeCancelsIdle`].
- **Amp turned off or moved off source 9 while streaming:**
  - The amp reports `Main.Power=Off`, or `Main.Source=N` with N ≠ 9: call `client.leave()` and `display.set_enabled(false)` [`LeavesOnSourceChange`, `LeavesOnPowerOff`].
  - When not streaming, there's no `leave()` [`NoLeaveWhenStopped`].
  - A return to 9 calls `display.set_enabled(true)`.
- **MA volume and mute:**
  - `on_ma_volume(p)`: if the amp is on source 9, send `Main.Volume=<to_db(p) formatted %.1f>` and remember `last_pct=p`. If the amp is on another source, ignore it [`IgnoresMaVolumeOnOtherSource`].
  - `on_ma_muted` sends `Main.Mute=On|Off`, with the same source rule.
- **Amp volume and mute:**
  - `Main.Volume=d`: `pct=to_pct(d)`. If `pct != last_pct`, call `client.report_volume(pct)` and set `last_pct=pct` [`NoVolumeEchoToMa`, `ReportsKnobChange`].
  - `Main.Mute` is reported the same way, compared with the last reported mute.
- **Remote:**
  - `Media.Action=v`: only if power is on and source is 9, `parse_media_action(v)` → `client.send_command(a)` [`ForwardsRemoteOnSource9`, `IgnoresRemoteOnOtherSource`].
  - `PlayPause` maps to Pause while streaming and Play otherwise.

- [ ] **Step 1: Write the failing tests** named above, using `FakeAmp` (records sends, with a settable state), `FakeClient` (records calls) and an explicit `Clock::time_point`.
  - Example: `PowersOnAndSelects`. Start in state power=false, source=2. Call `on_stream_start(t0)`. Sends are `[Main.Power=On]`. Then `on_amp_message({"Main.Power","On"}, t0+3s)` and `tick(t0+3s)`. Sends are now `[Main.Power=On, Main.Source=9]`. Then `tick(t0+6s)`. Nothing more is sent.
- [ ] **Step 2:** Run `ctest -R Policy`. Expected: FAIL.
- [ ] **Step 3: Implement** with explicit members: `streaming_`, `pending_select_deadline_` (optional), `idle_deadline_` (optional), `last_pct_` (optional), `last_muted_` (optional).
- [ ] **Step 4:** Run `ctest -R Policy`. Expected: PASS.
- [ ] **Step 5: Commit** with "player: policy state machine".

---

### Task 7: App wiring, `main`, and a host run against a real Music Assistant

**Files:**
- Create: `player/src/app.{h,cpp}`, `player/src/main.cpp`
- Modify: `player/CMakeLists.txt` (if needed)

**Interfaces:**
- Consumes everything above, plus the sendspin-cpp API:
  - `SendspinClient(SendspinClientConfig)`, `add_player(PlayerRoleConfig)`, `add_metadata()`, `add_controller()`
  - `set_persistence_provider`, `set_network_provider`, `set_unpaired_access_enabled`, `set_listener`, `start()`, `loop()`, `leave()`
  - `PlayerRole::update_volume/update_muted/notify_audio_played/stream_info()`
  - `MetadataRole::get_track_progress_ms()`
  - `ControllerRole::send_command`; `controller_state` for supported commands
- Produces: `sendspin-nad [--config PATH] [--state-dir DIR] [--amp DEV|none] [--sink alsa|wav:PATH] [--version]`. The defaults are `/etc/sendspin-nad.conf`, `/var/lib/sendspin-nad`, `/dev/ttymxc1` and `alsa`.

- [ ] **Step 1: Implement `App`.**
  - `App` owns the client, `AmpLink` (or a no-op AmpPort for `--amp none`), `Display`, `Policy`, `AudioSink` and the device.
  - It implements `PlayerRoleListener`, `MetadataRoleListener`, `ControllerRoleListener`, `SendspinClientListener` and `ClientPort`.
  - `on_audio_output` calls `AudioSink::write` (on the sync thread), with notify bound to `player->notify_audio_played`.
  - `on_stream_start` and `on_stream_end` go to `Policy`. `on_stream_end` also posts `AudioSink::stop()`.
  - Main loop, every 20 ms:
    - `client.loop()`
    - `amp.take_messages()` → `policy.on_amp_message`
    - `amp.pump(now)`
    - `policy.tick(now)`
    - once a second while streaming, `display.set_progress_ms(metadata->get_track_progress_ms())`
  - `on_track_metadata` → `display.set_track(...)`. Set quality on the first `on_audio_output` of each new format, via a flag the main loop reads.
  - `FilePersistenceProvider` (vendored) at `<state-dir>/state.json`. Before `start()`, call `set_unpaired_access_enabled(Config::allow_unpaired)` (it isn't persisted). Set `PlayerRoleConfig::fixed_delay_us = Config::delay_us`.
  - Formats are built from Global Constraints and filtered by `Config::formats` (`all`, or a comma list such as `44100,48000,96000`).
  - `SendspinClientConfig`: `name`, `product_name` "C368 MDC", `manufacturer` "NAD (unofficial)", and `software_version` from `version.h`.
  - Write the pairing token to `<state-dir>/pairing-token` (0600) and to syslog/stderr. Get it from wherever the library exposes it; see `docs/integration-guide.md` on pairing.
  - SIGTERM/SIGINT → `client.stop()`, `amp.stop()`, `sink.stop()`, exit 0.
- [ ] **Step 2: Host smoke test.** `./sendspin-nad --version` prints `sendspin-nad <ver> (sendspin-cpp v0.10.0)`.
- [ ] **Step 3: Host run against MA.**
  - Start a throwaway MA with `docker run --network host ghcr.io/music-assistant/server:latest`. Use a Linux host on the LAN, because host networking is needed for mDNS; the Pi at 192.168.1.93 works if Docker is there. Otherwise use Docker Desktop with host networking enabled.
  - Advertise the native player by hand: `dns-sd -R sendspin-nad-test _sendspin._tcp local 8928 path=/sendspin` on the Mac.
  - Run `./sendspin-nad --amp none --sink wav:/tmp/out.wav --state-dir /tmp/snad`, plus a pty-backed fake amp: `--amp /dev/ttysNNN` from `socat -d -d pty,raw,echo=0 pty,raw,echo=0`, reading the other end with `cat`.
  - In MA: Connect unpaired, play a 44.1 track then a 96 kHz track, pause, skip.
  - Expected:
    - `/tmp/out.wav` grows.
    - The fake amp's pty shows `Main.Power=On`, `Main.Source=9`, `UI.Title=…`, `UI.PlayState=Play`/`Pause`, and `UI.PlayTime` ticking.
    - The log shows a reopen at 96000.
  - The household MA may also discover the test player. Don't connect it there.
- [ ] **Step 4: Commit** with "player: wire sendspin-cpp client to audio, amp and display".

---

### Task 8: Buildroot package, overlay, image

**Files:**
- Create:
  - `package/sendspin-nad/Config.in`
  - `package/sendspin-nad/sendspin-nad.mk`
  - `board/nad-c390/overlay/etc/inittab`: Buildroot's default, plus `::respawn:/usr/bin/sendspin-nad`
  - `board/nad-c390/overlay/etc/sendspin-nad.conf`: commented defaults
  - `board/nad-c390/overlay/etc/avahi/services/sendspin.service`: `_sendspin._tcp`, port 8928, `txt-record path=/sendspin`, name `%h`
- Modify: `Config.in` (`source "$BR2_EXTERNAL_NAD_PATH/package/sendspin-nad/Config.in"`), `external.mk` (`include $(sort $(wildcard $(BR2_EXTERNAL_NAD_PATH)/package/*/*.mk))`), `configs/nad_c390_defconfig`

- [ ] **Step 1: Write the package.** `sendspin-nad.mk` is a `cmake-package` with:
  - `SITE = $(BR2_EXTERNAL_NAD_PATH)/player`, `SITE_METHOD = local`, `DEPENDENCIES = alsa-lib`
  - `CONF_OPTS = -DNAD_BUILD_TESTS=OFF -DFETCHCONTENT_FULLY_DISCONNECTED=OFF`. Buildroot disconnects FetchContent by default; the Docker build has network access.
  - an install command that creates `$(TARGET_DIR)/var/lib/sendspin-nad` with mode 700
  
  `Config.in` depends on `BR2_INSTALL_LIBSTDCPP` and `BR2_TOOLCHAIN_GCC_AT_LEAST_10`, and selects `BR2_PACKAGE_ALSA_LIB`.
- [ ] **Step 2: Update the defconfig.** Add `BR2_PACKAGE_SENDSPIN_NAD=y`, `BR2_PACKAGE_AVAHI=y` and `BR2_PACKAGE_AVAHI_DAEMON=y`. Keep D-Bus off.
- [ ] **Step 3: Build and inspect.** Run `./build.sh`. Expected: `out/rootfs.tar` contains `usr/bin/sendspin-nad`, `etc/avahi/services/sendspin.service`, the respawn line in `etc/inittab`, `etc/init.d/S50avahi-daemon` (or similar), `chroot-init`, and `root/.ssh/authorized_keys`, which comes from `local/authorized_keys`, a gitignored file the builder must have. Check with `tar -tvf out/rootfs.tar | grep -E 'sendspin-nad|sendspin.service|authorized_keys|chroot-init'`.
- [ ] **Step 4: Commit** with "Add sendspin-nad Buildroot package and services".

---

### Task 9: On-card verification and tuning (needs the owner)

**Files:**
- Modify: `player/src/amp_protocol.cpp` (the media action table from Task 1), `player/src/display.cpp` (`quality_text` and the field length from Task 1), `board/nad-c390/overlay/etc/sendspin-nad.conf` (`formats`, if a rate failed), `README.md` (roadmap ticks, pairing instructions), `docs/HARDWARE.md`

- [ ] **Step 1: Apply Task 1's results.** Update the provisional values, run `ctest` (expected: pass), and commit.
- [ ] **Step 2: Install and boot.** With the card on BluOS: `tools/install-to-card.sh <card-ip>`, then boot by hand (`docs/BOOT.md`). Expected: `ps` shows `sendspin-nad` and `avahi-daemon`, and `logread` shows the pairing token.
- [ ] **Step 3: Check CPU.** From the household MA, play a 24/192 FLAC track. Run `top -b -n 5 -d 2` on the card. Expected: `sendspin-nad` under 50 % CPU and no xruns in `logread`. If it's over, set `formats` to drop FLAC above 96 kHz (PCM only at those rates; see the spec's Formats section), rebuild, and recheck.
- [ ] **Step 4: Owner checklist** (record pass or fail in the commit message):
  - play an album
  - skip and seek
  - display text and progress
  - quality shown
  - 44.1 → 96 track change with no click
  - pause and resume within 10 min, amp stays on
  - pause over 10 min, amp switches off (temporarily set `idle_off_min=1` to test)
  - switch to CD while playing: the amp leaves the group and the others keep playing
  - next play from MA takes the amp back
  - knob and MA slider follow each other
  - remote play, pause, next and previous
  - watchdog: `kill -STOP` the watchdog, and the card resets within about 5 s. Optional, and only with the owner's OK.
- [ ] **Step 5: Commit and push** with "Verify sendspin-nad on the card", once the owner agrees to push.
