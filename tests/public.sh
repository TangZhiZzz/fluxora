#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p target
version=$(./version.sh)
clang "-DFLUXORA_VERSION=\"$version\"" -fobjc-arc -Isrc -framework Cocoa -framework ServiceManagement -framework Network -framework SystemConfiguration -framework CoreWLAN -lsqlite3 tests/public.m -o target/public-check
target/public-check --check -private NO -autoCheck NO
