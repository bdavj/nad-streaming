# Hardware notes (C390 / BluOS MDC card)

These are facts we observed on a working card, recorded for interoperability.

## Board
- Freescale i.MX53 (Cortex-A8, 800 MHz), 256 MB RAM, 4 GB eMMC.
- Serial console: `ttymxc0`, 115200 8N1.
- Ethernet: FEC, 100 Mbit.

## eMMC layout
| Area | Contents |
|---|---|
| sector 1536 | U-Boot environment (128 KiB, CRC) |
| sector 12288 (0x3000) | kernel uImage, device tree appended (U-Boot reads 0x2800 sectors) |
| p1 | upgrade/recovery system |
| p2 | BluOS root (read-only) |
| p3 | `/var/data`, ext4, read-write. **We install here.** |
| p4 | security store. **Don't touch.** |

## Audio
- ALSA card `imx-n110-analog`, device `hw:0,0` (SSI → I2S to the amp's DAC).
- Accepts `S16_LE` and `S24_LE` (in 32-bit containers), 2 channels, 32 000–192 000 Hz.
- No mixer controls. Volume is set on the amp.

## Amp control UART
- `/dev/ttymxc1`, 115200 8N1, raw.
- NAD ASCII protocol: each message is `\r<Key>=<Value>\r`. Queries are `\r<Key>?\r`.
- Useful keys:
  - `Main.Power=On|Off`
  - `Main.Source=9` (the MDC card input on a C368)
  - `Main.Volume=<dB>`
  - `Main.Mute`
- Display text, shown while the amp is on the card's input:
  - `UI.Title`, `UI.Artist`, `UI.Album`
  - `UI.PlayState`, `UI.PlayTime`, `UI.TotalTime`
  - `UI.Quality`
- **The amp only reports to the card while the card's input is selected.** Switching to another input, for example CD, sends the card nothing. The card has to ask: `Main.Source?` and `Main.Power?` are answered whatever the input. The player polls both every 2 s while the amp is on.
- When you send `Main.Model?`, the amp replies `Main.Model=C368` and `Media.SetSourceID=9`. It also announces its state (`Main.*`) when it powers on.

## Measured (2026-12-07)
- **Output rates are exact.** Measured on `hw:0,0` (S24_LE, 10 ms periods, 40 s each) for 44100, 48000, 88200, 96000, 176400 and 192000 Hz. Every rate matched its nominal value to within the measurement resolution (±0.025 %, one period).
- **Remote → card**, confirmed with the amp's own remote in **BLS** mode. In AMP mode the amp sends nothing for Pause.

  | Message | Meaning |
  |---|---|
  | `Media.Action=Play` | play |
  | `Media.Action=Pause` | pause |
  | `Media.Action=Stop` | stop |
  | `Media.Action=SkipForward` | next track |
  | `Media.Action=SkipBack` | previous track, or restart the current one |
- **`UI.Quality` display text and the maximum field length** are not yet measured. The player defaults to text like `FLAC 24/96` and 64 bytes.
