#!/bin/bash
# SPDX-FileCopyrightText: 2026 masterxq
# SPDX-License-Identifier: GPL-2.0-or-later
#
# debian/build.sh [--data] [OUT]: build Debian packages of the committed HEAD
# in a throwaway debian:forky container for this machine's architecture, into
# OUT (default ../keyloom-deb). Uncommitted changes are not part of the build.
# The arm64 packages come from GitHub Actions, which runs this on an arm64
# machine; ARCH=arm64 on another machine emulates arm64 with qemu-user.
#
# Two source packages come from this tree:
#   keyloom        the keyboard and keyloom-speech-service (debian/),
#                  architecture dependent
#   keyloom-data   (--data) the models keyloom-prediction-<lang> and
#                  keyloom-speech-<lang> (tools/data/debian/), architecture
#                  independent; tools/data/build-data.sh downloads the inputs
#                  during the build (pinned by SHA-256), so it needs network
#
# The version is <project version>.git<commit date UTC, YYYYMMDD.HHMMSS>
# .g<commit>. For keyloom the commit is HEAD; for keyloom-data it is the last
# commit that changed its inputs (tools/data, tools/lm), so a commit that
# changes only the code leaves the version of the models as it is. Every
# later commit builds a higher version. The epoch 1: lets the 1.0 versions
# sort above the earlier versions 6.8.3.git<date>.<commit>; file names and
# VERSION carry the version without the epoch, as dpkg names the files.
set -euo pipefail
cd "$(dirname "$0")/.."
DATA=0
[ "${1:-}" != --data ] || { DATA=1; shift; }
ARCH=${ARCH:-$(case $(uname -m) in aarch64) echo arm64 ;; x86_64) echo amd64 ;; *) uname -m ;; esac)}
SUITE=${SUITE:-forky}
OUT=$(mkdir -p "${1:-../keyloom-deb}" && cd "${1:-../keyloom-deb}" && pwd)
fail() { echo "build.sh: $*" >&2; exit 1; }

[ -z "$(git status --porcelain --untracked-files=no)" ] \
	|| echo "build.sh: uncommitted changes are left out, building HEAD" >&2
up=$(sed -n 's/^set(PROJECT_VERSION "\([0-9.]*\)").*/\1/p' CMakeLists.txt)
[ -n "$up" ] || fail "no project version in CMakeLists.txt"
if [ $DATA = 1 ]; then
	P=keyloom-data
	C=$(git log -1 --format=%H HEAD -- tools/data tools/lm)
	[ -n "$C" ] || fail "no commit with tools/data"
	PKGDIR=tools/data/debian
	BUILD=source,all
	BUILDDEP=--indep-only
else
	P=keyloom
	C=$(git rev-parse HEAD)
	PKGDIR=debian
	BUILD=source,any
	BUILDDEP=--arch-only
fi
stamp=$(TZ=UTC git log -1 --date=format-local:%Y%m%d.%H%M%S --format=%cd "$C")
V=$up.git$stamp.g$(git rev-parse --short=7 "$C")
EPOCH=1:
echo "$P $V for $ARCH"

W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
S=$W/$P-$V
mkdir -p "$S"
if [ $DATA = 1 ]; then
	git archive "$C" tools/data tools/lm LICENSES | tar -x -C "$S"
	mv "$S/tools/data/debian" "$S/debian"
else
	git archive HEAD | tar -x -C "$S"
fi

# This build's changelog entry, dated by the commit
branch=$(git rev-parse --abbrev-ref HEAD)
{
	printf '%s (%s) %s; urgency=medium\n\n' "$P" "$EPOCH$V" "$SUITE"
	printf '  * Build of %s at %s.\n\n' "$branch" "$C"
	printf ' -- %s  %s\n\n' "$(sed -n 's/^Maintainer: //p' "$PKGDIR/control")" "$(git log -1 --format=%cD "$C")"
	cat "$PKGDIR/changelog"
} > "$S/debian/changelog"

docker run --rm --platform "linux/$ARCH" -e P="$P" -e V="$V" -e BUILD="$BUILD" -e BUILDDEP="$BUILDDEP" \
	-e HUID="$(id -u)" -e HGID="$(id -g)" -v "$W:/b" -v "$OUT:/out" "debian:$SUITE" sh -c '
set -eu
trap "chown -R \$HUID:\$HGID /out /b" EXIT
export DEBIAN_FRONTEND=noninteractive LC_ALL=C.UTF-8
apt-get update -qq > /tmp/apt.log 2>&1 || { tail -20 /tmp/apt.log; exit 1; }
apt-get install -y -qq --no-install-recommends build-essential dpkg-dev fakeroot ca-certificates xz-utils >> /tmp/apt.log 2>&1 \
	|| { tail -20 /tmp/apt.log; exit 1; }
cd /b/$P-$V
apt-get build-dep -y $BUILDDEP -P nocheck --no-install-recommends ./ >> /tmp/apt.log 2>&1 || { tail -40 /tmp/apt.log; exit 1; }
export DEB_BUILD_OPTIONS="nocheck noautodbgsym parallel=$(nproc)" DEB_BUILD_PROFILES=nocheck
dpkg-buildpackage --build=$BUILD -us -uc > /b/build.log 2>&1 || { cp /b/build.log /out/failed_build.log; tail -80 /b/build.log; exit 1; }
cd /b
cp ./*_$V*.deb ${P}_$V.dsc ${P}_$V.tar.* ${P}_$V*.buildinfo /out/
cp build.log /out/${P}_${V}_build.log'

cd "$OUT"
has() { # has <deb> <path>: the package holds the file
	[ -f "$1" ] || fail "no $1"
	dpkg-deb -c "$1" > "$W/contents"
	grep -q " \./$2\$" "$W/contents" || fail "$1: no /$2"
}
if [ $DATA = 1 ]; then
	for l in de en; do
		has keyloom-prediction-${l}_${V}_all.deb usr/share/keyloom/prediction/$l.lm
		for f in encoder.int8.onnx decoder.int8.onnx joiner.int8.onnx tokens.txt; do
			has keyloom-speech-${l}_${V}_all.deb usr/share/keyloom/speech/$l/$f
		done
	done
	A=all
else
	has keyloom_${V}_$ARCH.deb usr/bin/keyloom
	has keyloom-speech-service_${V}_$ARCH.deb usr/share/dbus-1/services/io.github.masterxq.Speech.service
	A=$ARCH
fi
sha256sum -- ./*_"$V"* | sed 's| \./| |' > SHA256SUMS."$V"
cp SHA256SUMS."$V" SHA256SUMS
printf 'version=%s\nname=%s_%s_%s\n' "$V" "$P" "$V" "$A" > VERSION
cat SHA256SUMS
