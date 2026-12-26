#!/bin/sh
# Installs Snuffle into ~/.local, together with the packages it needs.
#   curl -fsSL https://snuffle.whirlybyte.dev/install.sh | sh
# Remove it again:
#   curl -fsSL https://snuffle.whirlybyte.dev/install.sh | sh -s -- --uninstall
set -eu

from=${SNUFFLE_FROM:-https://github.com/DerDieDasLian/snuffle/releases/latest/download}
to=$HOME/.local
icons='scalable/apps/snuffle.svg 16x16/apps/snuffle.png 24x24/apps/snuffle.png 32x32/apps/snuffle.png symbolic/apps/snuffle-symbolic.svg'

case ${LC_ALL:-${LC_MESSAGES:-${LANG:-}}} in de*) de=1 ;; *) de= ;; esac
say() { if [ "$de" ]; then printf '%s\n' "$2"; else printf '%s\n' "$1"; fi; }
stop() { say "$1" "$2" >&2; exit 1; }

get() {
  if command -v curl >/dev/null; then curl -fsSL -o "$2" "$1"
  else wget -qO "$2" "$1"; fi
}

root() {
  if [ "$(id -u)" = 0 ]; then "$@"
  elif command -v sudo >/dev/null; then sudo "$@"
  elif command -v doas >/dev/null; then doas "$@"
  else stop "sudo is missing. Please install these packages yourself, then run this again." "sudo fehlt. Bitte installiere diese Pakete selbst und starte das hier noch einmal."; fi </dev/null
}

refresh() {
  if command -v update-desktop-database >/dev/null; then update-desktop-database -q "$to/share/applications" 2>/dev/null || :; fi
  touch "$to/share/icons/hicolor" 2>/dev/null || :
}

uninstall() {
  [ -e "$to/bin/snuffle" ] || stop "Snuffle is not installed in $to." "Snuffle ist nicht in $to installiert."
  # Other apps would ask a file chooser that is gone
  if [ -e "$to/share/xdg-desktop-portal/portals/snuffle.portal" ] || grep -qs "$to/bin/snuffle" "$to/share/dbus-1/services/"*.service; then
    stop "Snuffle still works for other apps. Turn off the switches under Settings → Default app first, then run this again." \
         "Snuffle arbeitet noch für andere Apps. Schalte erst unter Einstellungen → Standard-App alles aus und starte das hier noch einmal."; fi
  rm -f "$to/bin/snuffle" "$to/share/applications/snuffle.desktop"
  for i in $icons; do rm -f "$to/share/icons/hicolor/$i"; done
  refresh
  say "Snuffle is gone. Your settings are still in ~/.config, and the installed packages stay because other programs may use them." \
      "Snuffle ist entfernt. Deine Einstellungen liegen noch in ~/.config, und die installierten Pakete bleiben, weil andere Programme sie brauchen könnten."
}

# need: Snuffle does not start without these. nice: previews, Windows shares and MySQL.
packages() {
  if command -v pacman >/dev/null; then
    need='qt6-base qt6-svg qt6-wayland qt6-translations libarchive postgresql-libs sqlite libsecret glib2 gvfs'
    nice='poppler poppler-glib mpv ffmpegthumbnailer gvfs-smb mariadb-libs'
    have='pacman -T'; add='pacman -S --needed --noconfirm'
  elif command -v apt-get >/dev/null; then
    need='libqt6widgets6 libqt6svg6 libqt6network6 libqt6dbus6 qt6-wayland qt6-translations-l10n libarchive13 libpq5 libsqlite3-0 libsecret-1-0 gvfs libglib2.0-bin'
    nice='poppler-utils libpoppler-glib8 libmpv2 ffmpegthumbnailer gvfs-backends libmariadb3'
    have=false; add='env DEBIAN_FRONTEND=noninteractive apt-get install -y'
  elif command -v dnf >/dev/null; then
    need='qt6-qtbase-gui qt6-qtsvg qt6-qtwayland qt6-qttranslations libarchive libpq sqlite-libs libsecret gvfs'
    nice='poppler-utils poppler-glib mpv-libs ffmpegthumbnailer gvfs-smb mariadb-connector-c'
    have='rpm -q'; add='dnf install -y'
  elif command -v zypper >/dev/null; then
    need='libQt6Widgets6 libQt6Svg6 libQt6Network6 libQt6DBus6 qt6-wayland qt6-translations libarchive13 libpq5 libsqlite3-0 libsecret-1-0 gvfs glib2-tools'
    nice='poppler-tools libpoppler-glib8 libmpv2 ffmpegthumbnailer gvfs-backends libmariadb3'
    have='rpm -q'; add='zypper --non-interactive install'
  else
    say "I don't know your package manager, so I leave the packages to you: Qt 6 (base, svg, wayland), libarchive, libpq, sqlite, libsecret, glib." \
        "Deinen Paketmanager kenne ich nicht, die Pakete musst du selbst installieren: Qt 6 (base, svg, wayland), libarchive, libpq, sqlite, libsecret, glib."
    return 0
  fi
  # shellcheck disable=SC2086 # the lists are meant to be split
  $have $need >/dev/null 2>&1 && need=
  # shellcheck disable=SC2086
  $have $nice >/dev/null 2>&1 && nice=
  [ "$need$nice" ] || return 0
  say "Snuffle uses these packages, missing ones are installed now (this may ask for your password):" \
      "Snuffle nutzt diese Pakete, fehlende werden jetzt installiert (dafür kann dein Passwort nötig sein):"
  printf '  %s\n' "$need $nice"
  case $add in *apt-get*) root apt-get update -qq || : ;; esac
  # shellcheck disable=SC2086
  if [ "$need" ] && ! root $add $need; then stop "The packages could not be installed. Update your system first, then try again. Snuffle was not installed." \
    "Die Pakete ließen sich nicht installieren. Aktualisiere erst dein System und versuch es noch einmal. Snuffle wurde nicht installiert."; fi
  # shellcheck disable=SC2086
  if [ "$nice" ] && ! root $add $nice; then
    say "Some packages for previews are missing. Snuffle works without them." "Ein paar Pakete für Vorschauen fehlen. Snuffle läuft auch ohne sie."; fi
}

main() {
  [ -z "${SUDO_USER:-}" ] || stop "Please run this without sudo. It asks when it needs it." "Bitte ohne sudo starten. Wenn es nötig ist, wird gefragt."
  if [ "${1:-}" = --uninstall ]; then uninstall; return; fi
  [ "$(uname -s)-$(uname -m)" = Linux-x86_64 ] || stop "There is only a ready-made version for Linux on x86_64. You can build Snuffle yourself, see the README." \
    "Fertig gibt es Snuffle nur für Linux auf x86_64. Du kannst es selbst bauen, siehe README."
  tmp=$(mktemp -d)
  trap 'rm -rf "$tmp"' EXIT
  trap 'exit 1' HUP INT TERM
  file=snuffle-linux-x86_64.tar.gz

  say "Downloading Snuffle …" "Lade Snuffle herunter …"
  if ! get "$from/$file" "$tmp/$file" || ! get "$from/SHA256SUMS" "$tmp/SHA256SUMS"; then
    stop "The download failed. Nothing was changed." "Der Download hat nicht geklappt. Es wurde nichts geändert."; fi
  (cd "$tmp" && grep "  $file\$" SHA256SUMS | sha256sum -c - >/dev/null 2>&1) ||
    stop "The download is damaged. Nothing was changed." "Der Download ist beschädigt. Es wurde nichts geändert."
  tar -C "$tmp" -xzf "$tmp/$file"

  packages
  QT_QPA_PLATFORM=offscreen "$tmp/snuffle/bin/snuffle" --version >/dev/null 2>"$tmp/why" || {
    cat "$tmp/why" >&2
    stop "Snuffle does not start on this system. It needs Debian 12, Ubuntu 24.04 or something newer. Snuffle was not installed." \
         "Snuffle startet auf diesem System nicht. Es braucht Debian 12, Ubuntu 24.04 oder etwas Neueres. Snuffle wurde nicht installiert."; }

  mkdir -p "$to/bin" "$to/share/applications"
  cp "$tmp/snuffle/bin/snuffle" "$to/bin/.snuffle-new"
  mv -f "$to/bin/.snuffle-new" "$to/bin/snuffle"
  # In desktop files a path with spaces needs quotes
  sed "s|^Exec=.*|Exec=\"$to/bin/snuffle\" %u|" "$tmp/snuffle/share/applications/snuffle.desktop" > "$to/share/applications/snuffle.desktop"
  for i in $icons; do mkdir -p "$to/share/icons/hicolor/${i%/*}"; cp "$tmp/snuffle/share/icons/hicolor/$i" "$to/share/icons/hicolor/$i"; done
  refresh

  say "Done! $("$to/bin/snuffle" --version) is in your app menu." "Fertig! $("$to/bin/snuffle" --version) ist in deinem App-Menü."
  case :$PATH: in *":$to/bin:"*) ;; *) say "To start it from a terminal, use $to/bin/snuffle." "Im Terminal startest du es mit $to/bin/snuffle." ;; esac
}

# Last line, so that a download that breaks off does nothing
main "$@"
