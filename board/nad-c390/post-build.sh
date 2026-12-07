#!/bin/sh
# Buildroot post-build: $1 = target dir.
set -e
TARGET_DIR=$1
BOARD_DIR=$(dirname "$0")
EXT_DIR=$(cd "$BOARD_DIR/../.." && pwd)

# Static first process: the kernel starts it from the data partition (see docs/BOOT.md).
"$HOST_DIR/bin/arm-buildroot-linux-gnueabihf-gcc" -static -Os -s \
	-o "$TARGET_DIR/chroot-init" "$BOARD_DIR/src/chroot-init.c"

# Root SSH keys come from local/authorized_keys (not in git).
if [ -f "$EXT_DIR/local/authorized_keys" ]; then
	install -d -m 700 "$TARGET_DIR/root/.ssh"
	install -m 600 "$EXT_DIR/local/authorized_keys" "$TARGET_DIR/root/.ssh/authorized_keys"
else
	echo "post-build: WARNING: no local/authorized_keys, so SSH login will not work (serial console only)" >&2
fi

# Run the player under init, logs to syslog. Appended (not overlaid) so Buildroot's generated getty line stays.
if ! grep -q sendspin-nad "$TARGET_DIR/etc/inittab"; then
	echo "::respawn:/bin/sh -c 'exec /usr/bin/sendspin-nad 2>&1 | /usr/bin/logger -t sendspin-nad'" >> "$TARGET_DIR/etc/inittab"
fi

# Keep dropbear's host key across boots: Buildroot points /etc/dropbear at tmpfs when the rootfs isn't remounted rw.
if [ -L "$TARGET_DIR/etc/dropbear" ]; then
	rm "$TARGET_DIR/etc/dropbear"
	install -d -m 755 "$TARGET_DIR/etc/dropbear"
fi
