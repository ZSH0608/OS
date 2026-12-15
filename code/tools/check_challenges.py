"""Build isolated Lab7 images and check the kernel serial console under QEMU."""
import os
from pathlib import Path
import select
import shutil
import subprocess
import tempfile
import time


CASES = {
    "normal": ["[sync] contention and handoff PASS", "[rcu] new reader sees v2",
               "[rcu] old reader still sees v1, writer blocked", "[rcu] reclaimed v1",
               "[rcu] nested reads, grace period and cleanup PASS", "init check memory pass."],
    "TEST_DEADLOCK": ["[sync] deadlock: circular wait", "waits for B held by",
                      "waits for A held by"],
    "TEST_RECURSION": ["[sync] recursive lock: A"],
    "TEST_CS_OVERLAP": ["[sync] critical section overlap: shared"],
}


def boot(case, markers):
    monitor = case != "normal"
    if monitor:
        markers = markers + ["Welcome to the kernel debug monitor", "K> ",
                             "help - Display this list of commands.", "K> "]
    command = [os.environ.get("QEMU", "qemu-system-riscv64"), "-machine", "virt",
               "-nographic", "-bios", "default", "-kernel", "bin/ucore.img",
               "-monitor", "none", "-no-reboot"]
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT) as proc:
        deadline = time.monotonic() + 30
        output = bytearray()
        pos = 0
        try:
            for marker in markers:
                while marker.encode() not in output[pos:]:
                    left = deadline - time.monotonic()
                    if left <= 0 or not select.select([proc.stdout], [], [], left)[0]:
                        raise TimeoutError(f"{case}: missing {marker}")
                    chunk = os.read(proc.stdout.fileno(), 4096)
                    if not chunk:
                        raise RuntimeError(f"{case}: exited before {marker}")
                    output.extend(chunk)
                pos = output.index(marker.encode(), pos) + len(marker)
                if marker == "K> " and b"help - Display" not in output:
                    proc.stdin.write(b"help\r")
                    proc.stdin.flush()
            print(case, "PASS", flush=True)
        finally:
            proc.terminate()
            text = output.decode(errors="replace").replace("\r\n", "\n").replace("\r", "\n")
            start = text.find("[sync]")
            print(text[start:] if start >= 0 else text[-650:], flush=True)


def main():
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as tmp:
        shutil.copytree(root, tmp, dirs_exist_ok=True,
                        ignore=shutil.ignore_patterns("obj", "bin", ".git"))
        os.chdir(tmp)
        for case, markers in CASES.items():
            flags = "" if case == "normal" else "-D" + case
            subprocess.run(["make", "-s", "clean"], check=True)
            build = subprocess.run(["make", "-j4", "DEFS=" + flags],
                                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            if build.returncode:
                print(build.stdout.decode(errors="replace"))
                build.check_returncode()
            boot(case, markers)


if __name__ == "__main__":
    main()
