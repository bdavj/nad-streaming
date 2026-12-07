# Booting

The card's U-Boot has `bootdelay=0`, but you can still stop it by sending keystrokes (spaces) on the serial console as soon as the U-Boot banner appears. `tools/uboot-console.py` does this automatically. It runs on any Linux box attached to the UART (a Raspberry Pi works well), logs the console to `/tmp/nad-console.log`, and sends each line written to the FIFO `/tmp/nad-console.in`.

At the `U-Boot >` prompt:

```
setenv bootargs console=ttymxc0,115200 root=/dev/mmcblk0p3 rw rootwait rootfstype=ext4 init=/sendspin/chroot-init
mmc read 0 ${loadaddr} 0x3000 0x2800
bootm
```

This loads the card's own kernel from the eMMC and runs it with our root. The system gets an address by DHCP on `eth0` and starts dropbear, with a login getty on the serial console.

## Rules

- **Never run `saveenv`.** Leaving the environment untouched is what makes a power-cycle a guaranteed way back to BluOS.
- Don't write to the eMMC boot partitions, the raw area before partition 1, or partition 4 (security store).
- Don't use U-Boot's `dhcp`/`tftp`. The network stack hangs on this board and needs a power-cycle.
- The i.MX watchdog is fed by BusyBox `watchdog` (`S01watchdog`). If the system hangs, the card resets and boots BluOS.
- `reboot` may halt the card rather than restart it. Power-cycle at the mains instead.
