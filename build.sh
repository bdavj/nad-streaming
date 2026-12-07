#!/bin/sh
# Build the root filesystem in Docker (Buildroot needs a case-sensitive FS, so the build lives in a volume).
# Output: out/rootfs.tar
set -e
cd "$(dirname "$0")"
BR_VERSION=${BR_VERSION:-2025.02.x}
mkdir -p out
docker run --rm -i \
  -v nad-br-build:/build -v "$PWD:/ext:ro" -v "$PWD/out:/out" \
  -e BR_VERSION="$BR_VERSION" -e TARGET="${1:-all}" \
  debian:bookworm sh -s <<'IN'
set -e
export DEBIAN_FRONTEND=noninteractive
apt-get -qq update >/dev/null
apt-get -qq install -y --no-install-recommends build-essential git ca-certificates file wget cpio unzip rsync bc \
  python3 perl libncurses-dev >/dev/null
id br >/dev/null 2>&1 || useradd -m br
chown br /build; chown br /out 2>/dev/null || chmod 777 /out
su br -c '
set -e
cd /build
[ -d buildroot ] || git clone -q --depth 1 -b "$BR_VERSION" https://gitlab.com/buildroot.org/buildroot.git
cd buildroot
make -s BR2_EXTERNAL=/ext O=/build/out nad_c390_defconfig
make -C /build/out $TARGET
cp /build/out/images/rootfs.tar /out/rootfs.tar
'
IN
ls -la out/
