#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
(cd vendor && sha256sum -c SHA256SUMS)
mkdir -p build
work=$(mktemp -d "$PWD/build/work.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
cp -r src/. vendor/. "$work/"
(cd "$work"; bash ../../scripts/build-portal.sh; bash ../../scripts/build-worker.sh)
install -d build/bin
install -m755 "$work"/bin/* build/bin/
install -m644 src/compositor.frag build/
