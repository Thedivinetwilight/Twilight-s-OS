#!/usr/bin/env python3
"""Boot a Twilight OS image under QEMU + OVMF and capture the serial log.

The runner is intentionally explicit about its inputs so a boot result can be
reproduced from the log:

  * firmware (OVMF code + a freshly seeded NVRAM image),
  * machine type / memory / CPU model,
  * the exact QEMU command line, echoed into the log header.

Exit status is 0 only when the serial log contains every required marker.  A
build that merely compiles is never reported as a successful boot.
"""

import argparse
import os
import shutil
import subprocess
import sys
import time

DEFAULT_QEMU = shutil.which("qemu-system-x86_64") or "qemu-system-x86_64"

REQUIRED_MARKERS = [
    "TWILIGHT OS 0.0.1",
    "kernel entry reached",
    "serial console online",
    "memory map",
    "BOOT OK",
]

FORBIDDEN_MARKERS = [
    "BOOT FAILED",
    "PANIC",
    "No bootable device",
]


def seed_nvram(template, destination):
    """Create a writable OVMF variable store from a template.

    The template is copied verbatim: its header contains meaningful zero bytes
    (and a region previously expanded to 0xFF), so rewriting either value
    invalidates the store and OVMF hangs before reaching the boot manager.
    If no template is available, an all-0xFF store of the standard size is
    used, which OVMF will reformat on first boot.
    """
    if os.path.exists(template):
        shutil.copyfile(template, destination)
    else:
        with open(destination, "wb") as dst:
            dst.write(b"\xff" * 540672)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--qemu", default=os.environ.get("QEMU", DEFAULT_QEMU))
    parser.add_argument("--firmware-dir", required=True,
                        help="directory containing edk2-x86_64-code.fd and vars template")
    parser.add_argument("--iso", help="ISO image to boot from a CD-ROM")
    parser.add_argument("--disk", help="raw disk image to boot as a hard disk")
    parser.add_argument("--serial-log", required=True)
    parser.add_argument("--timeout", type=int, default=90)
    parser.add_argument("--memory", default="512M")
    parser.add_argument("--machine", default="q35")
    parser.add_argument("--expect-failure", action="store_true",
                        help="require the kernel to report a clean boot failure "
                             "instead of a successful boot")
    args = parser.parse_args(argv)

    if not args.iso and not args.disk:
        parser.error("one of --iso or --disk is required")

    workdir = os.path.dirname(os.path.abspath(args.serial_log))
    os.makedirs(workdir, exist_ok=True)

    code = os.path.join(args.firmware_dir, "edk2-x86_64-code.fd")
    vars_template = os.path.join(args.firmware_dir, "edk2-i386-vars.fd")
    if not os.path.exists(code):
        sys.exit("OVMF code image not found: %s" % code)

    nvram = os.path.join(workdir, "OVMF_VARS.fd")
    seed_nvram(vars_template, nvram)

    if os.path.exists(args.serial_log):
        os.remove(args.serial_log)

    command = [
        args.qemu,
        "-machine", args.machine,
        "-m", args.memory,
        "-accel", "tcg",
        "-no-reboot",
        "-display", "none",
        "-drive", "if=pflash,unit=0,format=raw,file=%s,readonly=on" % code,
        "-drive", "if=pflash,unit=1,format=raw,file=%s" % nvram,
        "-serial", "file:%s" % args.serial_log,
        "-monitor", "none",
    ]
    if args.iso:
        command += ["-cdrom", args.iso, "-boot", "d"]
    if args.disk:
        command += ["-drive", "file=%s,format=raw,if=ide,index=0" % args.disk]

    print("QEMU command:")
    print("  " + " ".join(command))

    started = time.time()
    timed_out = False
    process = subprocess.Popen(command, stdin=subprocess.DEVNULL,
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    try:
        while process.poll() is None:
            if time.time() - started > args.timeout:
                timed_out = True
                process.terminate()
                break
            if _log_is_complete(args.serial_log):
                time.sleep(1.0)
                process.terminate()
                break
            time.sleep(0.5)
    finally:
        try:
            process.wait(timeout=10)
        except subprocess.TimeoutExpired:
            process.kill()

    log = ""
    if os.path.exists(args.serial_log):
        with open(args.serial_log, "rb") as handle:
            log = handle.read().decode("utf-8", "replace")

    print("\n--- serial log tail ---")
    print(log[-4000:] if log else "<empty>")

    if args.expect_failure:
        # The kernel must report the rejection, run its panic path and halt --
        # and must never print success.
        required = ["PANIC", "boot information validation failed", "system halted"]
        forbidden_here = ["BOOT OK"]
        missing = [marker for marker in required if marker not in log]
        forbidden = [marker for marker in forbidden_here if marker in log]
        print("\n--- boot verdict (negative test) ---")
        if missing:
            print("MISSING markers: %s" % ", ".join(missing))
        for marker in forbidden:
            print("FORBIDDEN marker present: %s" % marker)
        if missing or forbidden:
            print("NEGATIVE BOOT TEST: FAIL")
            return 1
        print("NEGATIVE BOOT TEST: PASS (invalid boot information handled safely)")
        return 0

    missing = [marker for marker in REQUIRED_MARKERS if marker not in log]
    forbidden = [marker for marker in FORBIDDEN_MARKERS if marker in log]

    print("\n--- boot verdict ---")
    if missing:
        print("MISSING markers: %s" % ", ".join(missing))
    for marker in forbidden:
        print("FORBIDDEN marker present: %s" % marker)
    if timed_out:
        print("QEMU was terminated after %ds" % args.timeout)

    if missing or forbidden:
        print("BOOT TEST: FAIL")
        return 1

    print("BOOT TEST: PASS")
    return 0


def _log_is_complete(path):
    try:
        with open(path, "rb") as handle:
            return b"BOOT OK" in handle.read()
    except OSError:
        return False


if __name__ == "__main__":
    sys.exit(main())
