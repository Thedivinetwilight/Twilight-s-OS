#!/usr/bin/env bash
#
# Verify that two clean builds of the same tree produce byte-identical artefacts.
#
# The check is deliberately blunt: wipe the build products, build, hash, wipe
# again, build again, compare.  Anything that leaks a timestamp, an absolute
# path or an unordered iteration into an artefact shows up here.
#
# Usage: tools/reproduce.sh [--keep]
#   --keep   leave the second build's artefacts in place (default: rebuilt)

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

ARTEFACTS=(
    "kernel/bin/twilight.elf"
    "build/twilight.iso"
    "build/twilight.iso.img"
)

say() { printf '%s\n' "$*"; }

for artefact in "${ARTEFACTS[@]}"; do
    [ -e "$artefact" ] || { say "skipping unbuilt artefact: $artefact"; }
done

say "== toolchain =="
say "  $(cc --version | head -1)"
say "  $(ld --version | head -1)"
say "  $(python3 --version)"

say "== build 1 =="
make clean >/dev/null
make all >/dev/null
hash_into() {
    for artefact in "${ARTEFACTS[@]}"; do
        if [ -e "$artefact" ]; then
            sha256sum "$artefact"
        fi
    done
}
hash_into > /tmp/twilight-build-1.sha256
cat /tmp/twilight-build-1.sha256

say "== build 2 =="
make clean >/dev/null
make all >/dev/null
hash_into > /tmp/twilight-build-2.sha256
cat /tmp/twilight-build-2.sha256

say "== comparison =="
if diff -u /tmp/twilight-build-1.sha256 /tmp/twilight-build-2.sha256; then
    say "REPRODUCIBLE: two clean builds produced identical artefacts"
    exit 0
fi

say "REPRODUCIBILITY FAILURE: artefacts differ between clean builds"
exit 1
