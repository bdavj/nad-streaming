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

- Don't run `saveenv` at the U-Boot prompt. Change the default boot only with `nad-boot` (below), which leaves BluOS's own `bootcmd_mmc` untouched.
- Don't write to the eMMC boot partitions, the raw area before partition 1, or partition 4 (security store).
- Don't use U-Boot's `dhcp`/`tftp`. The network stack hangs on this board and needs a power-cycle.
- The i.MX watchdog is fed by BusyBox `watchdog` (`S01watchdog`). If the system hangs, the card resets and boots whatever `nad-boot` last chose.
- `reboot` may halt the card rather than restart it. Power-cycle at the mains instead.

## Making it the default

Once the system works when booted by hand, make it boot on its own. On the card:

```
nad-boot            # shows the current choice
nad-boot sendspin   # boot this system from now on
nad-boot bluos      # go back to BluOS on the next power-cycle
```

`nad-boot` uses U-Boot's `fw_setenv` (config in `/etc/fw_env.config`: 128 KiB at eMMC byte `0xC0000`). It adds `bootargs_sendspin` and `bootcmd_sendspin` and points `bootcmd` at them; BluOS's `bootcmd_mmc` stays as it was, so `nad-boot bluos` is a one-word revert.

**Back up the environment first** (from either system):

```
ssh root@<card> 'dd if=/dev/mmcblk0 bs=512 skip=1536 count=256' > uboot-env.bin
```

**If the card no longer boots** (for example the data partition was wiped), stop U-Boot on the serial console as above and either boot BluOS once with `run bootcmd_mmc`, or restore the default with `setenv bootcmd run bootcmd_mmc` then `saveenv`. Note that a BluOS factory reset reformats the data partition, removing this system: switch back with `nad-boot bluos` before doing one.
