/*
 * First process on the C390 card when booted with
 *   root=/dev/mmcblk0p3 rw init=/sendspin/chroot-init
 * p3 is BluOS's data partition; our root filesystem lives in /sendspin on it.
 * Mount devtmpfs inside it, chroot, and hand over to BusyBox init (keeping PID 1).
 * Built static, because the partition root has no libc.
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <unistd.h>

#define ROOT "/sendspin"

int main(int argc, char **argv)
{
	(void)argc;
	if (mount("devtmpfs", ROOT "/dev", "devtmpfs", 0, NULL) && errno != EBUSY)
		fprintf(stderr, "chroot-init: mount devtmpfs: %s\n", strerror(errno));
	if (chroot(ROOT) || chdir("/")) {
		fprintf(stderr, "chroot-init: chroot %s: %s\n", ROOT, strerror(errno));
		return 1;
	}
	argv[0] = "/sbin/init";
	execv("/sbin/init", argv);
	fprintf(stderr, "chroot-init: exec /sbin/init: %s\n", strerror(errno));
	return 1;
}
