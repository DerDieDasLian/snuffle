#!/bin/bash
# Builds Snuffle.app and dist/Snuffle-mac-arm64.dmg on a Mac with an Apple chip.
# Needs qmake and macdeployqt of an official Qt 6 in PATH, and from Homebrew: libpq, mariadb-connector-c, pkgconf.
# The app is only signed for this computer ("ad hoc"). Set SIGN_ID to a "Developer ID Application" certificate to sign it for others.
set -euo pipefail
cd "$(dirname "$0")/.."
version=$(sed -n 's/.*version = "\(.*\)".*/\1/p' src/branding.h)
brew=$(brew --prefix)
export PKG_CONFIG_PATH="$brew/opt/libpq/lib/pkgconfig:$brew/opt/openssl@3/lib/pkgconfig:$brew/opt/sqlite/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
rm -rf build-mac && mkdir -p build-mac dist
cd build-mac
qmake ../mac/mac.pro
make -j"$(sysctl -n hw.ncpu)"
app=Snuffle.app
sed -i '' "s/@VERSION@/$version/g" $app/Contents/Info.plist
cp ../LICENSE $app/Contents/Resources/
mkdir -p $app/Contents/Resources/translations && cp "$(qmake -query QT_INSTALL_TRANSLATIONS)/qtbase_de.qm" $app/Contents/Resources/translations/
# MySQL and MariaDB: the library is loaded on demand, so it has to be put in by hand together with its sign-in plugins
mkdir -p $app/Contents/Frameworks $app/Contents/PlugIns/mariadb
cp -L "$brew/opt/mariadb-connector-c/lib/mariadb/libmariadb.3.dylib" $app/Contents/Frameworks/ 2>/dev/null || cp -L "$brew/opt/mariadb-connector-c/lib/libmariadb.3.dylib" $app/Contents/Frameworks/
plugins=$(find -L "$brew/opt/mariadb-connector-c" -name 'caching_sha2_password.so' -exec dirname {} \; | head -1)
for p in caching_sha2_password sha256_password mysql_clear_password client_ed25519 dialog; do [ ! -f "$plugins/$p.so" ] || cp -L "$plugins/$p.so" $app/Contents/PlugIns/mariadb/; done
chmod -R u+w $app/Contents/Frameworks $app/Contents/PlugIns
install_name_tool -id @rpath/libmariadb.3.dylib $app/Contents/Frameworks/libmariadb.3.dylib
extra=(-executable=$app/Contents/Frameworks/libmariadb.3.dylib)
for p in $app/Contents/PlugIns/mariadb/*.so; do extra+=("-executable=$p"); done
macdeployqt $app -verbose=1 "${extra[@]}"
# Nothing may point at Homebrew or the build machine any more
if find $app -type f \( -perm -u+x -o -name '*.dylib' -o -name '*.so' \) -exec otool -L {} + | grep -E '^\s+(/opt/homebrew|/usr/local|/Users)'; then echo "The app still needs files from this computer." >&2; exit 1; fi
if [ -n "${SIGN_ID:-}" ]; then codesign --force --deep --options runtime --timestamp -s "$SIGN_ID" $app; else codesign --force --deep -s - $app; fi
codesign --verify --deep --strict $app
rm -rf dmg && mkdir dmg && cp -R $app dmg/ && ln -s /Applications dmg/Applications
hdiutil create -quiet -volname Snuffle -srcfolder dmg -ov -format UDZO ../dist/Snuffle-mac-arm64.dmg
cd ../dist && shasum -a 256 Snuffle-mac-arm64.dmg
