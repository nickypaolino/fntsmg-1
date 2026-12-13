#!/usr/bin/env python3
"""The box on the FM-1 from the computer, over the USB console (fgbox.c / console.c):
  fm1.py cmd "fg"                 one command and its answer
  fm1.py shot out.png             capture of the real screen (15 bands through fgshot)
  fm1.py btn PLAY | key 0 | enc K1 3 | tap PLAY    touch the controls (FB_* / FE_* labels)
  fm1.py script FILE              one line per action: btn/tap/key/enc/wait MS/shot FILE/cmd TEXT
  fm1.py puerto                   which cu.usbmodem is the FM-1 (by its name in ioreg)
  fm1.py respaldo NAME            the flash's projects zone, read twice -> out/respaldo/
Opens and closes the port on every command (doesn't leave screen hanging)."""
import glob, os, sys, termios, time

BTN = ["FX", "SCL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC", "OCTDN", "OCTUP"]
ENC = ["SELECT", "ALGO", "PRESET", "K1", "K2", "K3", "K4"]
W2K = [0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26]   # blanca i -> tecla
B2K = [1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25]                       # negra i -> tecla


def fm1_tty():
    """The cu.usbmodem whose owner in ioreg is the FM-1 (BobOS/FNTSMG-1, Felucca or FM-1), never just the first one that shows up:
    with the SP-404 or another device connected, the first may not be the FM-1. FM1_TTY=/dev/... forces it."""
    if os.environ.get("FM1_TTY"):
        return os.environ["FM1_TTY"]
    import re, subprocess
    out = subprocess.run(["ioreg", "-r", "-c", "IOUSBHostDevice", "-l", "-w0"], capture_output=True, text=True).stdout
    found = []
    for blk in re.split(r"\n(?=\+-o )", out):
        name = re.search(r'"USB Product Name" = "([^"]*)"', blk)
        for tty in re.findall(r'"IOCalloutDevice" = "(/dev/cu\.usbmodem[^"]*)"', blk):
            found.append((name.group(1) if name else "?", tty))
    mine = [t for n, t in found if re.search(r"fntsmg|bobos|felucca|fm-1", n, re.I)]
    if len(mine) == 1:
        return mine[0]
    sys.exit("can't find exactly one FM-1 over USB (ports: %s). Use FM1_TTY=/dev/cu.usbmodem..." % (", ".join("%s=%s" % x for x in found) or "none"))


def port():
    fd = os.open(fm1_tty(), os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    a = termios.tcgetattr(fd)
    a[0] = 0; a[1] = 0; a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL; a[3] = 0
    a[4] = a[5] = termios.B115200
    termios.tcsetattr(fd, termios.TCSANOW, a)
    return fd


def cmd(text, wait=1.0, total=20):
    fd = port()
    os.write(fd, b'\r')
    time.sleep(.15)
    try:
        while os.read(fd, 4096):
            pass
    except BlockingIOError:
        pass
    os.write(fd, text.encode() + b'\r')
    out, t0, last = b'', time.time(), time.time()
    while time.time() - t0 < total and time.time() - last < wait:
        try:
            b = os.read(fd, 65536)
            if b:
                out += b; last = time.time()
                if out.rstrip().endswith(b'>'):
                    break
        except BlockingIOError:
            time.sleep(.01)
    os.close(fd)
    return out.decode('utf-8', 'replace')


def shot(path):
    from PIL import Image
    im = Image.new('RGB', (240, 240))
    px = im.load()
    for band in range(15):
        txt = cmd(f"fgshot {band}", wait=1.0)
        hexs = "".join(l.strip() for l in txt.splitlines() if l.strip() and all(c in "0123456789ABCDEF" for c in l.strip()))
        vals = [int(hexs[i:i + 4], 16) for i in range(0, len(hexs) - 3, 4)][:240 * 16]
        for i, v in enumerate(vals):
            c = ((v & 0xFF) << 8) | (v >> 8)                # (the bytes come swapped, as the screen wants them)
            px[i % 240, band * 16 + i // 240] = ((c >> 11) << 3, ((c >> 5) & 63) << 2, (c & 31) << 3)
    im.save(path)
    print("captura ->", path)


def flash_read(fd, a0, a1):
    """The zone [a0, a1) with flr (256 B per call, the console open the whole time)."""
    data = bytearray()
    for a in range(a0, a1, 256):
        n = min(256, a1 - a)
        os.write(fd, f"flr 0x{a:X} {n}\r".encode())
        out, t0 = b"", time.time()
        while time.time() - t0 < 5:
            try:
                b = os.read(fd, 65536)
                if b:
                    out += b
                    if out.rstrip().endswith(b">"):
                        break
            except BlockingIOError:
                time.sleep(.003)
        row = bytearray()
        for l in out.decode("ascii", "replace").splitlines():
            l = l.strip()
            if len(l) > 7 and l[6] == ":" and all(c in "0123456789ABCDEF" for c in l[:6]):
                row += bytes(int(h, 16) for h in l[7:].split())
        if len(row) != n:
            sys.exit(f"short read at 0x{a:X}: {len(row)} of {n}")
        data += row
        if (a - a0) % 0x8000 == 0:
            print(f"  0x{a:X}", flush=True)
    return bytes(data)


def respaldo(nombre, a0=0x97000, a1=0xE0000):
    """Two reads of the projects zone (slots, autosave, bank, YOURS, settings); if they match, it's saved."""
    import hashlib
    fd = port()
    os.write(fd, b"\r"); time.sleep(.2)
    try:
        while os.read(fd, 65536):
            pass
    except BlockingIOError:
        pass
    lec = []
    for k in range(2):
        print(f"read {k + 1} of 2: 0x{a0:X}..0x{a1:X}", flush=True)
        lec.append(flash_read(fd, a0, a1))
    os.close(fd)
    h = [hashlib.sha256(x).hexdigest() for x in lec]
    if h[0] != h[1]:
        sys.exit("the two reads are NOT the same: nothing is saved. Try again.")
    d = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "out", "respaldo")
    os.makedirs(d, exist_ok=True)
    f = os.path.join(d, f"fm1-zona-{a0:X}-{a1:X}-{nombre}.bin")
    open(f, "wb").write(lec[0])
    print("iguales, sha256", h[0], "->", os.path.abspath(f))


def do(a):
    k = a[0]
    if k == "cmd": print(cmd(" ".join(a[1:])))
    elif k == "shot": shot(a[1])
    elif k == "btn": cmd(f"fgb {BTN.index(a[1])} {a[2] if len(a) > 2 else 1}")
    elif k == "tap": cmd(f"fgb {BTN.index(a[1])} 1"); cmd(f"fgb {BTN.index(a[1])} 0")
    elif k == "key": cmd(f"fgk {a[1]} {a[2] if len(a) > 2 else 1}")
    elif k == "white": cmd(f"fgk {W2K[int(a[1])]} {a[2] if len(a) > 2 else 1}")
    elif k == "black": cmd(f"fgk {B2K[int(a[1])]} {a[2] if len(a) > 2 else 1}")
    elif k == "enc": cmd(f"fge {ENC.index(a[1])} {a[2]}")
    elif k == "wait": time.sleep(int(a[1]) / 1000)
    elif k == "puerto": print(fm1_tty())
    elif k == "respaldo": respaldo(a[1])
    else: sys.exit("? " + k)


if __name__ == "__main__":
    if sys.argv[1] == "script":
        for line in open(sys.argv[2]):
            line = line.split("#")[0].split()
            if line:
                do(line)
    else:
        do(sys.argv[1:])
