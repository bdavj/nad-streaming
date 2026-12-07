#!/usr/bin/env python3
"""NAD C390 serial console helper (runs on the Pi).

- Logs everything from the console to LOG (raw, flushed continuously).
- When the U-Boot banner appears, sends spaces for a few seconds to stop autoboot.
- Lines written to the FIFO IN are sent to the console (with CR).
"""
import os, sys, threading, time, serial

PORT = sys.argv[1] if len(sys.argv) > 1 else "/dev/ttyUSB0"
LOG = "/tmp/nad-console.log"
IN = "/tmp/nad-console.in"

s = serial.Serial(PORT, 115200, timeout=0.05)
log = open(LOG, "ab", buffering=0)
lock = threading.Lock()


def write(b):
    with lock:
        s.write(b)


def fifo_reader():
    if not os.path.exists(IN):
        os.mkfifo(IN)
    while True:
        with open(IN, "rb") as f:
            for line in f:
                write(line.rstrip(b"\r\n") + b"\r")


threading.Thread(target=fifo_reader, daemon=True).start()
log.write(b"\n=== nadcon started %s ===\n" % time.strftime("%F %T").encode())

tail = b""
spam_until = 0.0
while True:
    data = s.read(4096)
    now = time.time()
    if data:
        log.write(data)
        tail = (tail + data)[-512:]
        if b"U-Boot 20" in tail and spam_until == 0.0:
            spam_until = now + 6
            log.write(b"\n=== nadcon: U-Boot banner seen, sending keys ===\n")
        if spam_until and tail.rstrip().endswith(b">"):
            spam_until = -1.0  # prompt reached; stop for good until restart
            log.write(b"\n=== nadcon: prompt reached ===\n")
    if spam_until > 0 and now < spam_until:
        write(b" ")
        time.sleep(0.01)
    elif spam_until > 0 and now >= spam_until:
        log.write(b"\n=== nadcon: key window over, no prompt seen ===\n")
        spam_until = -1.0
