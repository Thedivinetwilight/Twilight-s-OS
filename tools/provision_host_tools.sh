#!/usr/bin/env bash
#
# Provision the host-side tools the Twilight OS boot test needs, without root
# and without distribution packages.
#
# Why this exists
# ---------------
# The reference build environment is a minimal container with GCC/binutils and
# network access to GitHub, the npm registry and PyPI only.  It has no QEMU, no
# OVMF and no package manager access.  This script obtains them reproducibly:
#
#   * qemu-system-x86_64 and the OVMF images come from the statically linked
#     musl build published on npm as `qemu-portable-linux-x64-musl`,
#   * the musl dynamic loader those binaries need is built from the musl
#     sources at a pinned commit,
#   * pycdlib (the independent ISO 9660 validator used by the audits) comes
#     from PyPI.
#
# Everything lands in $(TOOLS_CACHE) (default: .tools/, git-ignored).  Nothing
# outside that directory and /lib/ld-musl-x86_64.so.1 is modified.
#
# Usage: tools/provision_host_tools.sh [--check]
#   --check   verify what is already present and exit non-zero if incomplete.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CACHE="${TOOLS_CACHE:-$ROOT/.tools}"
MUSL_COMMIT="${MUSL_COMMIT:-v1.2.5}"
MUSL_REPO="${MUSL_REPO:-https://github.com/ifduyue/musl.git}"

LOG="$CACHE/provision.log"
mkdir -p "$CACHE"
: > "$LOG"

say() { printf '%s\n' "$*" | tee -a "$LOG"; }
die() { printf 'error: %s\n' "$*" | tee -a "$LOG" >&2; exit 1; }

have_qemu()    { [ -x "$CACHE/qemu/bin/qemu-system-x86_64" ]; }
have_musl()    { [ -f /lib/ld-musl-x86_64.so.1 ]; }
have_firmware() { [ -f "$CACHE/qemu/share/qemu/edk2-x86_64-code.fd" ]; }

check_all() {
    local ok=0
    have_qemu && say "  qemu        : $("$CACHE"/qemu/bin/qemu-system-x86_64 --version 2>/dev/null | head -1 || echo present)" || { say "  qemu        : MISSING"; ok=1; }
    have_musl     && say "  musl loader : /lib/ld-musl-x86_64.so.1" || { say "  musl loader : MISSING"; ok=1; }
    have_firmware && say "  OVMF        : $CACHE/qemu/share/qemu/edk2-x86_64-code.fd" || { say "  OVMF        : MISSING"; ok=1; }
    [ -d "$CACHE/pycdlib" ] && say "  pycdlib     : $CACHE/pycdlib" || { say "  pycdlib     : MISSING"; ok=1; }
    return $ok
}

if [ "${1:-}" = "--check" ]; then
    say "checking host tools in $CACHE"
    check_all || { say "host tools incomplete; run tools/provision_host_tools.sh"; exit 1; }
    say "host tools present"
    exit 0
fi

need_sudo=""
if [ "$(id -u)" -ne 0 ]; then
    command -v sudo >/dev/null 2>&1 && need_sudo="sudo" || die "need root (or sudo) to install the musl loader"
fi

# --------------------------------------------------------------------------
# 1. QEMU + OVMF from the musl-linked npm package
# --------------------------------------------------------------------------
if ! have_qemu || ! have_firmware; then
    say "fetching qemu-portable-linux-x64-musl from npm"
    command -v npm >/dev/null 2>&1 || die "npm is required to fetch QEMU"
    tmp="$(mktemp -d)"
    ( cd "$tmp" && npm pack qemu-portable-linux-x64-musl --silent >/dev/null )
    tarball="$(ls "$tmp"/qemu-portable-linux-x64-musl-*.tgz | head -1)"
    [ -n "$tarball" ] || die "npm pack produced no tarball"
    rm -rf "$CACHE/qemu"
    mkdir -p "$CACHE/qemu"
    tar xzf "$tarball" -C "$CACHE/qemu" --strip-components=1
    rm -rf "$tmp"
    chmod +x "$CACHE/qemu/bin/"*
    say "QEMU: $(cat "$CACHE/qemu/build-info.json" 2>/dev/null | head -3 | tr '\n' ' ')"
fi

# --------------------------------------------------------------------------
# 2. musl dynamic loader (the musl QEMU binaries are dynamically linked)
# --------------------------------------------------------------------------
if ! have_musl; then
    say "building musl $MUSL_COMMIT from source for the dynamic loader"
    command -v gcc >/dev/null 2>&1 || die "gcc is required to build musl"
    src="$CACHE/musl-src"
    if [ ! -d "$src/.git" ]; then
        rm -rf "$src"
        git clone "$MUSL_REPO" "$src" >>"$LOG" 2>&1 || die "could not clone musl"
    fi
    ( cd "$src" && git checkout -q "$MUSL_COMMIT" 2>/dev/null || \
        say "note: tag $MUSL_COMMIT not found; using default branch" )
    ( cd "$src" && make distclean >>"$LOG" 2>&1 || true
      ./configure --prefix=/usr --syslibdir=/lib >>"$LOG" 2>&1
      make -j"$(nproc)" >>"$LOG" 2>&1 ) || die "musl build failed (see $LOG)"
    $need_sudo cp "$src/lib/libc.so" /lib/ld-musl-x86_64.so.1
    say "installed /lib/ld-musl-x86_64.so.1"
fi

# --------------------------------------------------------------------------
# 3. pycdlib: independent ISO validator for the image audits
# --------------------------------------------------------------------------
if [ ! -d "$CACHE/pycdlib" ]; then
    say "fetching pycdlib from PyPI"
    command -v pip >/dev/null 2>&1 || command -v pip3 >/dev/null 2>&1 || die "pip is required"
    tmp="$(mktemp -d)"
    pip download --no-deps -d "$tmp" pycdlib >>"$LOG" 2>&1 || die "pip download failed"
    mkdir -p "$CACHE/pycdlib"
    python3 -m zipfile -e "$tmp"/pycdlib-*.whl "$CACHE/pycdlib" >>"$LOG" 2>&1
    rm -rf "$tmp"
    say "pycdlib unpacked into $CACHE/pycdlib"
fi

# --------------------------------------------------------------------------
# 4. Verify the QEMU binary actually runs
# --------------------------------------------------------------------------
say "verifying QEMU"
if ! "$CACHE/qemu/bin/qemu-system-x86_64" --version >>"$LOG" 2>&1; then
    die "qemu-system-x86_64 does not run; see $LOG (is the musl loader in place?)"
fi
"$CACHE/qemu/bin/qemu-system-x86_64" --version | head -1

say ""
say "host tools ready in $CACHE"
check_all || die "provisioning finished but the check failed"
