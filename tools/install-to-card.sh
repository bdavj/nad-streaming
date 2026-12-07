#!/bin/sh
# Copy out/rootfs.tar onto a card that is running BluOS, into /var/data/sendspin.
# This writes only to the BluOS data partition. Nothing else on the card is changed,
# and BluOS keeps booting normally until you boot this system by hand (docs/BOOT.md).
#   usage: tools/install-to-card.sh <card-ip>
set -e
CARD=${1:?usage: $0 <card-ip>}
TAR=$(dirname "$0")/../out/rootfs.tar
[ -f "$TAR" ] || { echo "no $TAR, run ./build.sh first" >&2; exit 1; }
# BluOS's dropbear only offers ssh-rsa.
SSH="ssh -o HostKeyAlgorithms=+ssh-rsa -o PubkeyAcceptedAlgorithms=+ssh-rsa root@$CARD"
$SSH 'D=/var/data/sendspin; rm -rf $D.new && mkdir -p $D.new && tar -x -C $D.new && rm -rf $D && mv $D.new $D && du -sh $D' < "$TAR"
