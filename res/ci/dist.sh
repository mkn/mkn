#!/usr/bin/env bash
# the distributed build: the server (bin/server, built before) on this machine, port 8888, and a
#  client built with mkn.ram; test/dist built through it with -n 1, its binary run here
set -euxo pipefail
CWD="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )" && cd "$CWD"/../..
ROOT=$PWD

./mkn build -dKa "-std=c++20 -fPIC" -w "io.cereal,mkn.ram[https]" -N dist -O 2 -g 0 \
  ${MKN_VERSIONS:+-P "$MKN_VERSIONS"}

TMP=$(mktemp -d)
bin/server/mkn -d "$TMP/server" &
SERVER=$!
trap 'kill $SERVER 2>/dev/null || true' EXIT
for _ in $(seq 50); do  # listening: no probe connection, an empty one stalls the server
  ss -ltn | grep -q ':8888 ' && break
  sleep 0.2
done

cp ~/.maiken/settings.yaml "$TMP/settings.yaml"
printf '\ndist:\n  nodes:\n  - host: localhost\n    port: 8888\n' >> "$TMP/settings.yaml"
cp -r test/dist "$TMP/project"
cd "$TMP/project"
timeout 300 "$ROOT/bin/dist/mkn" clean build -n 1 -x "$TMP/settings.yaml"  # never hangs CI
[ "$(bin/build/dist)" = 42 ]
