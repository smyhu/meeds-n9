#!/bin/sh
# make-deb.sh - builds meeds-n9_<VER>_armel.deb from build/meeds-n9 + qml/ + packaging/
set -e
D=$(cd "$(dirname "$0")/.." && pwd)
VER=${VER:-0.2.2}
OUTDIR=${OUTDIR:-$D/dist}
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
P=$T/data; mkdir -p $P/opt/meeds-n9/bin $P/opt/meeds-n9/qml $P/usr/share/applications $P/usr/share/icons/hicolor/80x80/apps $P/usr/share/doc/meeds-n9 $T/ctl
install -m 755 $D/build/meeds-n9 $P/opt/meeds-n9/bin/
install -m 644 $D/qml/*.qml $D/qml/*.js $D/qml/*.png $P/opt/meeds-n9/qml/
install -m 644 $D/packaging/meeds-n9.desktop $P/usr/share/applications/
install -m 644 $D/qml/meeds80.png $P/usr/share/icons/hicolor/80x80/apps/
install -m 644 $D/LICENSE $P/usr/share/doc/meeds-n9/copyright
SIZE=$(du -sk $P | cut -f1)
cat > $T/ctl/control <<CTL
Package: meeds-n9
Version: $VER
Architecture: armel
Maintainer: smyhu <smyhu@users.noreply.github.com>
Installed-Size: $SIZE
Depends: libc6 (>= 2.10), libqtcore4 (>= 4.7.4~), libqtgui4 (>= 4.7.4~), libqt4-network (>= 4.7.4~), libqt4-script (>= 4.7.4~), libqt4-declarative (>= 4.7.4~), libcontentaction0, qt-components (>= 1.0)
Section: user/network
Priority: optional
Homepage: https://github.com/smyhu/meeds-n9
Description: Browse the files on your Synology NAS
 Log in to a Synology DiskStation (DSM 6 or 7) through its File Station
 Web API, over HTTP or HTTPS. Browse shared folders as a list or a photo
 grid, search the current folder by pulling the list down, view pictures
 full screen, and download any file to MyDocs/Downloads/MeeDS and open it
 in the phone's own app. 2-step verification is supported: the code is
 asked once, then the NAS trusts the phone. Languages: en, pl.
 Not affiliated with Synology Inc.
 Designed and written by Claude (Anthropic) together with smyhu for the Nokia N9.
Maemo-Display-Name: MeeDS
Maemo-Flags: visible
CTL
printf 'Maemo-Icon-26: %s\n' "$(base64 -w0 $D/qml/meeds80.png)" >> $T/ctl/control
(cd $P && find . -type f | sed 's#^\./##' | sort | xargs -d '\n' md5sum) > $T/ctl/md5sums
entry() { printf 'S 15 com.nokia.maemo H 40 %s R %d %s\n' "$1" "${#2}" "$2"; }
(cd $P && find . -type f | sed 's#^\./##' | grep -v '^usr/share/' | sort | while read -r f; do entry "$(sha1sum "$f" | cut -d' ' -f1)" "$f"; done) > $T/ctl/digsigsums
(cd $T/ctl && tar czf ../control.tar.gz --owner=0 --group=0 --numeric-owner --format=gnu ./control ./md5sums ./digsigsums)
(cd $P && tar czf ../data.tar.gz --owner=0 --group=0 --numeric-owner --format=gnu .)
echo 2.0 > $T/debian-binary
mkdir -p $OUTDIR; DEB=$OUTDIR/meeds-n9_${VER}_armel.deb; rm -f $DEB
(cd $T && ar rc $DEB debian-binary control.tar.gz data.tar.gz)
md5sum $DEB
