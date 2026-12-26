#!/bin/sh
# Builds the files of a release into dist/: the program alone (for the updater), the package for install.sh and the checksums.
# Run it on the oldest system you want to support (the release uses Debian 12). It then runs on everything newer.
set -eu
cd "$(dirname "$0")"
name=snuffle-linux-$(uname -m)
rm -rf dist
mkdir -p dist/root
qmake6 PREFIX=/snuffle
make -j"$(nproc)"
make INSTALL_ROOT="$PWD/dist/root" install
cp LICENSE dist/root/snuffle/
strip dist/root/snuffle/bin/snuffle
cp dist/root/snuffle/bin/snuffle "dist/$name"
tar -C dist/root --owner=0 --group=0 -czf "dist/$name.tar.gz" snuffle
rm -rf dist/root
cd dist
sha256sum "$name" "$name.tar.gz" > SHA256SUMS
