"""Измерение запуска и загрузки большого ответа на локальном сервере."""

import argparse
import ctypes
import os
from pathlib import Path
import re
import statistics
import subprocess
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


CHUNK = b"x" * (64 * 1024)


class Payload(BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(self.server.payload_size))
        self.end_headers()
        prefix, suffix = b'{"payload":"', b'"}'
        remaining = self.server.payload_size - len(prefix) - len(suffix)
        self.wfile.write(prefix)
        while remaining:
            size = min(len(CHUNK), remaining)
            self.wfile.write(CHUNK[:size])
            remaining -= size
        self.wfile.write(suffix)

    def log_message(self, *_):
        pass


def memory_reader(pid):
    if os.name != "nt":
        def read():
            try:
                fields = Path(f"/proc/{pid}/status").read_text()
                return int(re.search(r"^VmRSS:\s+(\d+)", fields, re.MULTILINE)[1]) * 1024
            except (OSError, TypeError):
                return 0

        return read, lambda: None

    from ctypes import wintypes

    class Counters(ctypes.Structure):
        _fields_ = [("cb", wintypes.DWORD), ("faults", wintypes.DWORD)] + [
            (name, ctypes.c_size_t) for name in
            ("peak", "current", "peak_pool_paged", "pool_paged", "peak_pool_nonpaged",
             "pool_nonpaged", "pagefile", "peak_pagefile")
        ]

    kernel = ctypes.WinDLL("kernel32")
    psapi = ctypes.WinDLL("psapi")
    kernel.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    kernel.OpenProcess.restype = wintypes.HANDLE
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    psapi.GetProcessMemoryInfo.argtypes = [wintypes.HANDLE, ctypes.POINTER(Counters), wintypes.DWORD]
    handle = kernel.OpenProcess(0x0410, False, pid)

    def read():
        counters = Counters()
        counters.cb = ctypes.sizeof(counters)
        if handle and psapi.GetProcessMemoryInfo(handle, ctypes.byref(counters), counters.cb):
            return counters.peak
        return 0

    return read, lambda: kernel.CloseHandle(handle) if handle else None


def measure(executable, arguments):
    env = {**os.environ, "QT_FORCE_STDERR_LOGGING": "1"}
    with subprocess.Popen([str(executable), *arguments], stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, env=env,
                          encoding="utf-8", errors="replace") as process:
        read_memory, close_memory = memory_reader(process.pid)
        peak = 0
        deadline = time.monotonic() + 40
        try:
            while process.poll() is None:
                peak = max(peak, read_memory())
                if time.monotonic() >= deadline:
                    process.kill()
                    raise RuntimeError("Trace превысил время измерения.")
                time.sleep(0.02)
            output = process.communicate()[0]
        finally:
            close_memory()
        if process.returncode:
            raise RuntimeError(output or f"Код завершения {process.returncode}")
        return dict((key, int(value)) for key, value in re.findall(r"([a-z_]+)=(\d+)", output)), peak / 1048576


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("--mib", type=int, default=32, choices=range(1, 257), metavar="1–256")
    arguments = parser.parse_args()
    executable = arguments.executable.resolve()
    startup = [measure(executable, ["--smoke"]) for _ in range(3)]
    frames = [result["first_frame_ms"] for result, _ in startup]
    print(f"Запуск, первый кадр: {frames} мс, медиана {statistics.median(frames)} мс.")
    print(f"Запуск, пик рабочего набора: {max(memory for _, memory in startup):.1f} МиБ.")

    with ThreadingHTTPServer(("127.0.0.1", 0), Payload) as server:
        server.payload_size = arguments.mib * 1048576
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            result, peak = measure(executable, ["--profile-url", f"http://127.0.0.1:{server.server_port}/payload"])
        finally:
            server.shutdown()
            thread.join()

    if result.get("response_bytes") != arguments.mib * 1048576:
        raise RuntimeError("Приложение получило не весь ответ.")
    print(f"Ответ {arguments.mib} МиБ: {result['transfer_ms']} мс, пик памяти {peak:.1f} МиБ.")
    print(f"Максимальный интервал таймера интерфейса (целевой 16 мс): {result['max_ui_gap_ms']} мс.")
    print(f"Фрагмент в редакторе: {result['preview_chars']} символов.")


if __name__ == "__main__":
    main()
