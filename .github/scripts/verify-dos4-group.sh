#!/usr/bin/env bash
# Run in an Actions checkout containing dos/, webnp2/ and the native artifact.
set -euo pipefail
group=${1:?missing verification group}
media=native/ports/pc98/build/dos4
disk="$media/msdos4-pc98.xdf"
expected=$(jq -er .sha256 "$media/manifest.json")
check_image() { echo "$expected  $1" | sha256sum --check --status; }
check_image "$disk"
mkdir -p webnp2/public/test evidence/logs
base=http://127.0.0.1:5173/
(cd webnp2 && exec node node_modules/vite/bin/vite.js --host 127.0.0.1 --port 5173 --strictPort) > "evidence/logs/$group-server.log" 2>&1 &
server=$!
trap 'kill "$server" 2>/dev/null || true; wait "$server" 2>/dev/null || true' EXIT
timeout 30 bash -c 'until curl -fsS --output /dev/null "$1"; do sleep 1; done' _ "$base"
run_tool() {
  local tool=$1
  shift
  cp "$disk" "webnp2/public/test/dos4-$tool.xdf"
  node "dos/tools/$tool/verify-webnp2.mjs" webnp2 "$base" "evidence/tools/$tool/build/pc98-validation" "$@"
}
case "$group" in
  kdesk) run_tool window desktop ;;
  dos-tools)
    cp "$disk" webnp2/public/test/msdos4-pc98-ci.xdf
    DOS_VERSION=4 node dos/ports/pc98/verify-webnp2.mjs webnp2 msdos4-pc98-ci.xdf evidence/ports/pc98/build/dos4/validation
    run_tool filer
    run_tool editor
    run_tool window utilities
    ;;
  *) echo "Unknown group $group" >&2; exit 2 ;;
esac
check_image "$disk"
