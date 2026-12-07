# nad-sendspin-os

An open replacement operating system for the **NAD BluOS MDC card** (the C368/C388 card, board "C390", i.MX53). It turns the card into a dedicated [Sendspin](https://www.sendspin-audio.com/) player for Music Assistant, with lossless audio up to 24-bit/192 kHz and track info on the amp's front display.

> **Status: working, daily use on one C368.** Music Assistant finds the card on its own and plays to it lossless. Playing turns the amp on and selects the card's input, the knob and Music Assistant's volume follow each other, the remote's transport buttons work, and the card boots this system by itself.

Not affiliated with or endorsed by NAD Electronics, Lenbrook or BluOS. Trademarks belong to their owners. Use at your own risk.

## What's in this repo, and what isn't

This is a [Buildroot](https://buildroot.org/) external tree. Every file here was written for this project. **No NAD/BluOS code, firmware or images are included or downloaded.**

The system uses the card's own kernel and bootloader **in place, on your card**. The kernel holds NAD's drivers for the card's audio and amp hardware. Nothing NAD makes is copied, modified or redistributed.

## How it works

- The root filesystem is built from source and copied into a folder on the card's data partition (`/var/data/sendspin`).
- The card's existing kernel is started with a different `root=`/`init=`. It mounts the data partition and runs `chroot-init`, which switches into our filesystem.
- Try it first by booting it by hand from the serial console (nothing is saved; a power-cycle boots BluOS again). Once you're happy, `nad-boot sendspin` makes it the default. `nad-boot bluos` switches back. `nad-boot` only edits the U-Boot environment and keeps BluOS's own boot command; no kernel, bootloader or BluOS partition is ever written.
- To remove it completely: `nad-boot bluos`, power-cycle, then delete `/var/data/sendspin`.

See [docs/BOOT.md](docs/BOOT.md) for the full procedure and [docs/HARDWARE.md](docs/HARDWARE.md) for what we've learned about the hardware.

## You need

- A NAD amp with the BluOS MDC card (tested on a C368, card on BluOS 4.12).
- Root SSH access to the card under BluOS. You need this for the install.
- A 3.3 V USB–serial adapter on the card's debug UART (115200 8N1). You need it to reach U-Boot.
- Docker, for the build.

## Build

```sh
mkdir -p local && cat ~/.ssh/id_*.pub > local/authorized_keys   # keys for root SSH login
./build.sh                                                       # → out/rootfs.tar (first build ~1 h)
```

## Install and boot

```sh
tools/install-to-card.sh <card-ip>     # while the card is running BluOS
```

Then follow [docs/BOOT.md](docs/BOOT.md) to boot it from the serial console, and once it works, run `nad-boot sendspin` on the card to make it the default. After that the serial lead is only needed for recovery.

**A BluOS factory reset wipes the data partition, and with it this system.** Run `nad-boot bluos` first.

## Using it

- **Music Assistant** discovers the player (`_sendspin._tcp`, named after the card's hostname, `nad-sendspin`) and connects without pairing. To require pairing, set `allow_unpaired=0` in `/etc/sendspin-nad.conf`; the pairing key is then in `/var/lib/sendspin-nad/pairing-token`.
- **Starting playback** powers the amp on and selects the card's input (source 9 on a C368).
- **Switching the amp to another input** (CD, optical…) takes the player out of Music Assistant within about 2 seconds; other players in its group keep going. Switching back doesn't resume by itself: press Play, or play from Music Assistant.
- **Volume:** the amp's knob and Music Assistant's slider follow each other. 0–100 % maps to −70…−20 dB (`min_db`/`max_db`).
- **Remote:** put the NAD remote in **BLS** mode. Play, Pause, Next and Previous then control Music Assistant. In AMP mode the amp keeps Pause for itself. Stop is a real stop in either mode, so the next Play starts the track again.
- **Idle off:** after 10 minutes paused or stopped on the card's input, the card switches the amp to standby (`idle_off_min`). It leaves the amp alone if you've moved to another input.
- **Logs** go to syslog: `grep sendspin-nad /var/log/messages`.
- **AirPlay** isn't built in. Use Music Assistant's AirPlay Receiver plugin with this player as its output.

## Roadmap

- [x] Boot a custom root filesystem on the stock kernel
- [x] ALSA playback 32–192 kHz, S16/S24
- [x] Amp control over the internal UART (power, input select, display text)
- [x] Sendspin client (sendspin-cpp) as a service, discovered by Music Assistant
- [x] Now-playing metadata → amp display; play → power/input; idle → standby
- [x] Volume both ways; remote transport buttons
- [x] Persistent boot without a serial console (`nad-boot`)
- [ ] Measure `UI.Quality`'s maximum length on the amp's display
