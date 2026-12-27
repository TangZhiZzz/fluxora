#!/bin/sh
set -eu
cargo metadata --no-deps --locked --format-version 1 | python3 -c 'import json,sys;print(json.load(sys.stdin)["packages"][0]["version"])'
