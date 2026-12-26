#!/bin/sh
# Prueft die Dateiauswahl mit dem echten xdg-desktop-portal in einer eigenen D-Bus-Sitzung. Aendert nichts am System.
cd "$(dirname "$0")" || exit 1
K=$(mktemp -d); mkdir -p -m 700 "$K/run" "$K/data/xdg-desktop-portal/portals" "$K/config/xdg-desktop-portal"
N=org.freedesktop.impl.portal
printf '[portal]\nDBusName=%s.desktop.snuffle\nInterfaces=%s.FileChooser;\n' $N $N > "$K/data/xdg-desktop-portal/portals/snuffle.portal"
printf '[preferred]\ndefault=none\n%s.FileChooser=snuffle;\n' $N > "$K/config/xdg-desktop-portal/niri-portals.conf"
export HOME="$K" XDG_RUNTIME_DIR="$K/run" XDG_DATA_HOME="$K/data" XDG_CONFIG_HOME="$K/config" XDG_CURRENT_DESKTOP=niri SNUFFLE_PORTAL=1
P=$(ls /usr/lib/xdg-desktop-portal /usr/libexec/xdg-desktop-portal 2>/dev/null | head -1)
timeout 55 dbus-run-session -- sh -c "$P 2>'$K/log' & p=\$!; sleep 1; ./test portal; r=\$?; kill \$p; exit \$r"; r=$?
[ $r = 0 ] || tail -5 "$K/log"
for m in $(grep -o "$K[^ ]*" /proc/mounts); do fusermount3 -u "$m"; done; rm -rf "$K"; exit $r
