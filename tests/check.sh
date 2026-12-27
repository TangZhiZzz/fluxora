#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p target dist
version=$(./version.sh)
clang "-DFLUXORA_VERSION=\"$version\"" -fobjc-arc -Isrc -framework Cocoa -framework ServiceManagement -framework Network -framework SystemConfiguration -framework CoreWLAN -lsqlite3 tests/panels.m -o target/panels
python3 tests/local.py
./tests/layout.sh
