# nad-sendspin-os

An open replacement operating system for the **NAD BluOS MDC card** (the C368/C388 card, board "C390", i.MX53). It turns the card into a dedicated [Sendspin](https://www.sendspin-audio.com/) player for Music Assistant, with lossless audio up to 24-bit/192 kHz and track info on the amp's front display.

> **Status: early.** The system boots, plays 32–192 kHz at 16 and 24 bits, and controls the amp (power, input, display text). The Sendspin client is not integrated yet.

Not affiliated with or endorsed by NAD Electronics, Lenbrook or BluOS. Trademarks belong to their owners. Use at your own risk.

## What's in this repo, and what isn't

This is a [Buildroot](https://buildroot.org/) external tree. Every file here was written for this project. **No NAD/BluOS code, firmware or images are included or downloaded.**

The system uses the card's own kernel and bootloader **in place, on your card**. The kernel holds NAD's drivers for the card's audio and amp hardware. Nothing NAD makes is copied, modified or redistributed.

## How it works

- The root filesystem is built from source and copied into a folder on the card's data partition (`/var/data/sendspin`).
- At the U-Boot prompt, you start the card's existing kernel with a different `root=`/`init=`. The kernel mounts the data partition and runs `chroot-init`, which switches into our filesystem.
- **Nothing is flashed and the U-Boot environment is never saved.** A power-cycle always boots BluOS again. To remove it completely, delete `/var/data/sendspin`.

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

Then follow [docs/BOOT.md](docs/BOOT.md) to boot it from the serial console.

## Roadmap

- [x] Boot a custom root filesystem on the stock kernel
- [x] ALSA playback 32–192 kHz, S16/S24
- [x] Amp control over the internal UART (power, input select, display text)
- [ ] Sendspin client (sendspin-cpp) as a service
- [ ] Now-playing metadata → amp display; play/stop → power/input
- [ ] Persistent boot without a serial console
