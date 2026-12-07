# Sendspin player for the NAD MDC card: design

Date: 2026-12-07. Status: draft, reviewed by a builder check, awaiting owner approval.

## Intent

The card now boots our own Buildroot system (see `docs/BOOT.md`). It plays 32–192 kHz at 16 and 24 bits on `hw:0,0` and controls the amp over `/dev/ttymxc1`. This design turns that system into a **dedicated Sendspin player** for Music Assistant (MA) that does these things:

- plays lossless audio at the track's native rate, up to 24/192
- shows title, artist, album, play state and progress on the amp's display
- powers the amp on and switches its input when music starts, and off again when it's been idle
- links volume both ways between MA and the amp
- sends the NAD remote's play/pause/next/previous to MA

**Why.** The owner prefers Sendspin to BluOS and wants hi-res lossless at any rate. Today, Sendspin runs on a Raspberry Pi feeding the amp over optical, and there's no track display. The amp is used for this and, now and then, CD. It is not used for TV.

## Goals

1. The card appears in MA as a Sendspin player, plays in sync with other Sendspin players, and survives restarts and power cuts.
2. Audio reaches the DAC at the stream's own rate and depth. We advertise 44.1, 48, 88.2, 96, 176.4 and 192 kHz at 16 and 24 bits, FLAC and PCM, and the server picks. Nothing is resampled on the card.
3. The amp display shows the track (`UI.Title`, `UI.Artist`, `UI.Album`), the state (`UI.PlayState`), progress (`UI.PlayTime`, `UI.TotalTime`) and quality (`UI.Quality`).
4. **Power and input:**
   - When a stream starts, the card sends `Main.Power=On` and then `Main.Source=9`, whatever the amp was doing.
   - When playback stops, the amp stays on and shows the paused track.
   - If nothing has played for `idle_off_min` (default **10**) and the amp is still on source 9, the card sends `Main.Power=Off`. If the amp is on any other source, the card leaves it alone.
5. **Leaving the group:** if the amp is switched off (by its button or the remote), or moved to another input (CD), **while a stream is playing**, the card calls `client.leave()`. The amp drops out of its MA group and the other speakers keep playing.
   - The library says `leave()` only means something while the group is playing, and Sendspin has no paused state: a pause ends the stream. So if the amp goes to CD while MA is paused or stopped, the amp stays in its group.
   - **Agreed with the owner:** the next play on that group takes the amp back (power on, source 9). That's accepted. The amp is "basically Sendspin's".
   - If milestone 1 shows MA ignores `client/leave` even while playing, the same outcome is acceptable. No `set_available(false)`, and no "remember CD".
   - While the amp is on another source, the card ignores MA volume and mute changes, so a group volume change doesn't move the amp while CD is playing (*builder's call, by the designer*).
6. **Volume:** MA's 0–100 maps linearly to amp dB, between `min_db` (default −70) and `max_db` (default −20). Clamp anything out of range. Mute maps to `Main.Mute`. Turning the amp's knob, or using the remote, reports the inverse mapping back to MA. Ignore changes of less than 1 %.
7. **Remote:** `Media.Action=…` from the amp becomes a controller command to MA: play, pause, next or previous. `SkipForward` (next) has already been seen; the other values are found in milestone 1.

## Non-goals

- Power control from MA or Home Assistant. The Sendspin protocol has no power message, and MA's Sendspin player has no power control (`_attr_power_control = PLAYER_CONTROL_NONE` in `providers/sendspin/player.py`). An HA switch could be added later.
- Artwork. The amp's display is text only.
- Sendspin source, visualizer and colour roles. Opus.
- Booting without a serial console. That's a separate project. Until then, a power cut returns the card to BluOS.
- BluOS coexistence. BluOS doesn't run under this system.

## Anti-goals

- **Making the card unrecoverable.** Never write outside `/var/data/sendspin`. Never `saveenv`. Never touch p4, the boot partitions or the bridge micro.
- **Starving the watchdog.** The audio process may use a lot of CPU, but BusyBox `watchdog` must keep running. Give the player normal priority, or real-time with a bounded duty cycle; never starve PID 1.
- **Audible glitches from our own code** (clicks on a rate change, warble). Rate changes may have a short silence; they must not click.
- **Stealing the amp from CD unprompted.** The card only switches input when MA starts a stream.

## Constraints

- **CPU and memory:** i.MX53, Cortex-A8 at 800 MHz, single core, NEON, 256 MB RAM (≈220 MB free).
- **System:** our Buildroot (2025.02.x, glibc, GCC 13, BusyBox init and mdev, dropbear). The root is `/var/data/sendspin` on ext4, read-write and persistent.
- **ALSA `hw:0,0`:**
  - Formats `S16_LE` and `S24_LE`. S24 is 24 bits in a 32-bit container; packed 3-byte samples aren't supported, so 24-bit data must be expanded into 32-bit containers.
  - 2 channels; rate 32–192 kHz.
  - Period 8–16383 frames, buffer up to 131072 frames.
  - No mixer controls.
- **Amp UART:** `/dev/ttymxc1`, 115200 8N1, raw. Messages are `\r<Key>=<Value>\r`; queries are `\r<Key>?\r`. The amp announces its state on power-up and on every change (`Main.Power`, `Main.Source`, `Main.Volume=<dB with one decimal>`, `Main.Mute=On|Off`, `Media.Action=…`). The amp is a C368 on V1.75; the MDC slot is source 9.
- **Display value formats**, as observed from BluOS:
  - `UI.PlayTime` and `UI.TotalTime`: whole seconds (`-1` = unknown).
  - `UI.PlayState`: `Play` or `Pause`.
  - `UI.Quality`: BluOS sent a bitrate (`160000`). What the amp makes of other text is unknown (milestone 1).
  - The display only shows `UI.*` text while the amp is on source 9.
- **sendspin-cpp** (Apache-2.0, C++20). Pin the latest release tag; v0.10.0 is known to work, and the deprecated `on_audio_write`/`on_metadata` APIs are removed in v0.11. Roles used: player, metadata, controller.
  - `PlayerRoleListener`: `on_audio_output(pcm, AudioFormat, timeout_ms)`, `on_stream_start/end`, `on_volume_changed`, `on_mute_changed`.
  - `PlayerRole::update_volume()` and `update_muted()` report the amp's state to MA.
  - `MetadataRoleListener::on_track_metadata(TrackMetadata)` gives title, artist, album and progress. `get_track_progress_ms()` interpolates progress.
  - `ControllerRole::send_command()` sends PLAY, PAUSE, NEXT, PREVIOUS and so on.
  - `client.leave()` and `client.set_available()`.
  - The sink must call `notify_audio_played(frames, finish_time_us)` on the library clock (`CLOCK_MONOTONIC_RAW`, `SendspinClient::now_us()`).
- **Discovery:** the player must advertise `_sendspin._tcp` (port 8928, TXT `path=/sendspin`) over mDNS. MA connects to it.
- **Music Assistant** (2.10+, Sendspin provider): picks codec and rate from the player's supported formats. "Connect unpaired" and "Pair device" (token) both exist.
- **Build:** cross-compile in the existing Docker/Buildroot build. A native build on macOS/Linux is needed for tests.

## Approaches considered

1. **One C++ program on sendspin-cpp (chosen by the owner).** A single daemon, `sendspin-nad`, links the library and owns the ALSA output and the amp UART. The library already exposes every hook needed (metadata, controller and volume callbacks), so there's **no fork or upstream change**. It's lean on a slow CPU, and native rates are just reopening ALSA.
2. **The Python Sendspin client on the card.** Rejected: Python and its packages in the image, and a timing-sensitive loop on an 800 MHz core. Dropouts at 192 kHz are likely.
3. **The stock `sendspin-cpp` CLI player, plus a separate amp script.** Rejected: the CLI doesn't expose metadata or controller events, so the script would have to get them from MA or Home Assistant. That's two programs and an extra dependency.

## Design

### Processes

```
Music Assistant ──ws/Noise──▶ sendspin-nad ──ALSA hw:0,0──▶ SSI/I2S ──▶ amp DAC
                                  │   ▲
                                  ▼   │ /dev/ttymxc1 (NAD ASCII)
                                   amp (power, input, volume, display, remote)
avahi-daemon: static service file advertising _sendspin._tcp:8928
```

- **`sendspin-nad`** (new, C++20, in this repo under `player/`) is started by BusyBox init with `::respawn:` in `/etc/inittab`, so it restarts if it dies. It logs to syslog.
- **`avahi-daemon`** (Buildroot package) gets a static `/etc/avahi/services/sendspin.service`. The builder may use a lighter mDNS responder if avahi turns out to be heavy, provided MA discovers the player.

### Modules inside `sendspin-nad`

The modules are split so they can be built and tested independently, in parallel.

1. **`AlsaSink`** implements `on_audio_output`:
   - Opens `hw:0,0` for the incoming `AudioFormat`.
   - On a format change: drain or drop, close, reopen at the new rate.
   - `bits_per_sample` = 24 means packed 3-byte little-endian (checked in the v0.10.0 source), so always expand to `S24_LE` 32-bit containers. Odd depths, such as 20-bit FLAC, arrive rounded up to the next multiple of 8, with the samples in the top bits.
   - Take the format from each `on_audio_output` call, not from `on_stream_start()`. Old-format frames can still arrive after a new `on_stream_start()`. Play them out before reopening, and report any dropped frames as played.
   - Writes with blocking I/O, bounded by `timeout_ms`.
   - After each write, reports `notify_audio_played(frames, now_us + delay_frames·1e6/rate)`, using `snd_pcm_delay()` or `snd_pcm_status` hardware timestamps to get the delay.
   - Handles underruns (`-EPIPE`) by preparing again and letting the library hard-sync.
   - Buffer about 100–200 ms. The builder tunes this against CPU.
   - When idle (no stream), closes the device.
2. **`AmpLink`** owns `/dev/ttymxc1`:
   - Has a reader thread with a line parser (split on `\r`, ignore empty lines, tolerate `\n`).
   - Keeps the amp's state: power, source, volume dB and mute.
   - Rate-limits the writer: it coalesces `UI.*` updates, and never sends more than about 20 messages per second.
   - Exposes `power_on_and_select()`, `power_off()`, `set_volume_db()`, `set_mute()`, `show(track)` and `show_progress(sec)`.
   - Raises events for power, source, volume, mute and media actions.
   - On start, queries `Main.Power?`, `Main.Source?`, `Main.Volume?` and `Main.Mute?`.
3. **`Display`** turns MA metadata into `UI.*`:
   - On every `on_track_metadata`, sends title, artist and album. Each field is cut to the amp's limit; the builder finds it, assuming 64 characters until measured.
   - Sends `UI.TotalTime`, and `UI.PlayState=Play` or `Pause`.
   - While playing, sends `UI.PlayTime` once a second from `get_track_progress_ms()`.
   - Sends `UI.Quality` from the stream format. Its exact text is set in milestone 1.
   - Only sends while the amp is on source 9.
   - On `on_metadata_clear`, sends blank fields.
4. **`Policy`** is the glue: a small state machine with an injectable clock, unit-tested.
   - `on_stream_start` → `power_on_and_select()` (wait for the amp to report `Main.Power=On`, up to 5 s, before sending the source) → cancel the idle timer.
   - `on_stream_end` → `UI.PlayState=Pause` → start the idle timer.
   - When the idle timer fires and source = 9 and power = on → `power_off()`.
   - The amp reports `Main.Power=Off`, or `Main.Source≠9`, while we're streaming or holding the amp → `client.leave()`.
   - MA volume or mute → `AmpLink`. Amp volume or mute → `update_volume()`/`update_muted()`, using an echo guard so a value we just set isn't reported back.
   - `Media.Action` → `send_command(...)`, only while the amp is on source 9 and powered on, and only if the server lists the command in `supported_commands` (`send_command` drops anything else). While paused, play should resume.
   - Power on and switch input only on the transition from no stream to a stream. The library can fire `on_stream_start()` again for a format change mid-stream.
   - `on_stream_end()` also fires on disconnect and when the server drops the player role. Starting the idle timer for those is intended.
5. **`main`:**
   - Reads config from `/etc/sendspin-nad.conf` (key=value):
     - `name` (default: hostname)
     - `idle_off_min`, `min_db`, `max_db`
     - `allow_unpaired` (default on). The library defaults to off and doesn't save this setting, so call `set_unpaired_access_enabled(true)` before `start()` on every boot.
     - `delay_us`
     - `formats` (default: everything listed in Goal 2)
   - Keeps state (identity, pairings) in `/var/lib/sendspin-nad/state.json` (0600), using the library's file persistence example. Write it atomically (write a temp file, fsync, rename). "Survives power cuts" means this state is intact the next time the card is booted into this system; after a power cut the card itself goes back to BluOS.
   - Writes the pairing token to `/var/lib/sendspin-nad/pairing-token` and to syslog.

### Formats

Offer FLAC before PCM, at every listed rate, at 24 and 16 bits. If milestone 1 shows the CPU can't decode FLAC 24/192 in real time with headroom (target under 50 % CPU), drop the FLAC rates above 96 kHz and offer PCM for them instead. That's about 9.2 Mbit/s on 100 Mbit Ethernet, which is fine.

### Packaging

- `package/sendspin-nad/` is a Buildroot package built with CMake. It pulls sendspin-cpp and its dependencies, pinned by tag/hash. The builder decides whether to vendor through Buildroot's download cache.
- The defconfig gains: avahi (daemon, no D-Bus if possible), `alsa-lib`, the `sendspin-nad` package and its config.
- The overlay gains: the `inittab` respawn line, the avahi service file and a default `/etc/sendspin-nad.conf`.

## Verify early (milestone 1)

The design rests on these unknowns. Each one gets a measurement task, run on the card, before the full build:

1. **Remote buttons.** Run a logger on `/dev/ttymxc1` while the owner presses play, pause, next, previous, standby, volume and mute on the NAD remote and the front panel. Record every message.
2. **`UI.Quality`.** What the display shows for a few candidate strings (`160000`, `96000`, `FLAC 24/96`), plus the maximum length of the title and artist text.
3. **Exact rates.** Are 88.2 and 176.4 kHz exact (no drift) on this SSI clock? Use `hw_params` and a long `speaker-test`, and compare frame counts with wall time.
4. **CPU.** FLAC decode of 24/192 and 24/96 in sendspin-cpp on the card, using a native test harness with a discard sink.
5. **MA interop.** MA discovers, pairs with and plays to a native macOS build first, with a WAV-writing sink, then to the card.

## Testing

- Unit tests run natively for:
  - `Policy`: fake clock, fake amp and fake client
  - `AmpLink` parser and writer: pty pairs
  - `Display` formatting
  - `AlsaSink` format changes: ALSA's `null` plugin, or an interface fake
- **Which MA:** automated and integration tests use a throwaway MA in Docker on the build Mac, so pairing and grouping tests never touch the household MA. The final on-card test uses the household MA, with the owner present (*designer's call*). Milestone 1 item 1 needs the owner to press buttons, so schedule it with them.
- An integration test on a host: `sendspin-nad` built natively, with `--sink=wav` and `--amp=/dev/pts/N`, against a real MA. Check the UART traffic for the expected sequence.
- On the card: play an album, skip, seek, pause for under 10 minutes and resume, and pause for over 10 minutes (the amp goes off). Switch the amp to CD while playing (the amp leaves its MA group). Change rate between a 44.1 track and a 96 track (no click). Use the knob and the remote.

## Left to the builder

- Class and file layout, threading, buffer sizes.
- The mDNS responder choice (avahi unless it's too heavy).
- How to vendor dependencies.
- Exact `UI.Quality` text and field lengths, from milestone 1.
- Log wording and log levels.
