#!/usr/bin/env python3
"""Build, inspect and upload sound packs for the DCC sound decoder.

    python tools/soundpack.py build sounds/emd-diesel -o build/emd-diesel.bin
    python tools/soundpack.py build sounds/emd-diesel -o build/emd-adpcm.bin --format adpcm
    python tools/soundpack.py info build/emd-diesel.bin
    python tools/soundpack.py upload build/emd-diesel.bin            (port found automatically)
    python tools/soundpack.py upload build/emd-diesel.bin --port COM5

A pack holds every .wav of a folder, plus an optional pack.json manifest:

    {
      "name": "EMD GP38-2",
      "rpm":  [315, 315, 399, 483, 567, 652, 736, 820, 904],
      "cv":   {"151": 200, "160": 1}
    }

"rpm" is the engine speed of idle_loop, notch1_loop ... notch8_loop (used for
the rpm glide between notches). "cv" values are written once on the decoder
when it first sees this pack (volumes, function keys...).
The pack holds every .wav (mono, 16-bit; any sample rate, the decoder
resamples). On the decoder board it goes into the 16 MB W25Q128 chip; on a dev
board without that chip it goes into the 'sounds' partition of the ESP32-C3's
own flash (use --format adpcm there, the 4 MB chip is too small for PCM).
Only needs Python 3.8+ (and pyserial for 'upload', which PlatformIO ships).
"""
import argparse
import json
import os
import struct
import sys
import time
import wave
import zlib

MAGIC = b"DCCSND1\0"
HDR = struct.Struct("<8sHHII24s9HBB64s")  # 128 bytes
ENTRY = struct.Struct("<24sBBHIIhH")     # 40 bytes
FMT_PCM16, FMT_ADPCM = 1, 2

STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73,
        80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494,
        544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499,
        2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487,
        12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]
IDX = [-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8]


def adpcm_encode(samples, pred, idx):
    """IMA ADPCM, low nibble first. Returns (bytes, final_pred, final_idx)."""
    out = bytearray((len(samples) + 1) // 2)
    for i, s in enumerate(samples):
        step = STEP[idx]
        diff = s - pred
        nib = 0
        if diff < 0:
            nib = 8
            diff = -diff
        vd = step >> 3
        if diff >= step:
            nib |= 4; diff -= step; vd += step
        step >>= 1
        if diff >= step:
            nib |= 2; diff -= step; vd += step
        step >>= 1
        if diff >= step:
            nib |= 1; vd += step
        pred = pred - vd if nib & 8 else pred + vd
        pred = max(-32768, min(32767, pred))
        idx = max(0, min(88, idx + IDX[nib]))
        if i & 1:
            out[i >> 1] |= nib << 4
        else:
            out[i >> 1] = nib
    return bytes(out), pred, idx


def read_wav(path):
    with wave.open(path, "rb") as w:
        ch, width, rate, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        raw = w.readframes(n)
    if width != 2:
        raise SystemExit(f"{path}: need 16-bit WAV (got {8 * width}-bit)")
    samples = list(struct.unpack(f"<{n * ch}h", raw))
    if ch > 1:  # mix down to mono
        samples = [sum(samples[i:i + ch]) // ch for i in range(0, len(samples), ch)]
    return samples, rate


def load_manifest(folder):
    path = os.path.join(folder, "pack.json")
    if not os.path.exists(path):
        return {}
    with open(path) as fh:
        m = json.load(fh)
    rpm = m.get("rpm", [0] * 9)
    if len(rpm) != 9 or not all(0 <= int(r) < 65536 for r in rpm):
        raise SystemExit("pack.json: rpm needs 9 values (idle, notch 1..8)")
    cvs = {int(k): int(v) for k, v in m.get("cv", {}).items()}
    if len(cvs) > 16 or not all(1 <= k <= 255 and 0 <= v <= 255 for k, v in cvs.items()):
        raise SystemExit("pack.json: at most 16 cv entries, CV 1..255, value 0..255")
    return {"name": m.get("name"), "rpm": [int(r) for r in rpm], "cv": cvs}


def build(folder, out, fmt, name):
    man = load_manifest(folder)
    name = name or man.get("name") or os.path.basename(os.path.normpath(folder))
    files = sorted(f for f in os.listdir(folder)
                   if f.lower().endswith(".wav") and not f.startswith("_"))
    if not files:
        raise SystemExit(f"no .wav files in {folder}")
    if len(files) > 64:
        raise SystemExit("at most 64 sounds per pack")
    dir_size = HDR.size + ENTRY.size * len(files)
    offset = (dir_size + 3) & ~3
    entries, blobs = [], []
    for f in files:
        key = os.path.splitext(f)[0]
        if len(key) > 23:
            raise SystemExit(f"{f}: name longer than 23 characters")
        samples, rate = read_wav(os.path.join(folder, f))
        if fmt == "adpcm":
            # first pass finds a step size that suits the sound, so a loop
            # restarting at sample 0 does not glitch
            _, _, idx0 = adpcm_encode(samples[: min(len(samples), 4096)], samples[0], 0)
            pred0 = samples[0]
            data, _, _ = adpcm_encode(samples, pred0, idx0)
            code = FMT_ADPCM
        else:
            pred0 = idx0 = 0
            data = struct.pack(f"<{len(samples)}h", *samples)
            code = FMT_PCM16
        entries.append(ENTRY.pack(key.encode(), code, idx0, rate, offset, len(samples), pred0, 0))
        pad = (-len(data)) % 4
        blobs.append(data + b"\0" * pad)
        offset += len(data) + pad
    body = b"".join(entries)
    body += b"\0" * (((dir_size + 3) & ~3) - dir_size)
    body += b"".join(blobs)
    total = HDR.size + len(body)
    crc = zlib.crc32(body) & 0xFFFFFFFF
    cvs = man.get("cv", {})
    cvblob = b"".join(struct.pack("<HBB", k, v, 0) for k, v in sorted(cvs.items()))
    rpm = man.get("rpm", [0] * 9)
    hdr = HDR.pack(MAGIC, 1, len(files), total, crc, name.encode()[:23], *rpm, len(cvs), 0,
                   cvblob.ljust(64, b"\0"))
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, "wb") as fh:
        fh.write(hdr + body)
    print(f"wrote {out}: {len(files)} sounds, {total / 1e6:.2f} MB, {fmt}, crc {crc:08x}")
    return out


def info(path):
    data = open(path, "rb").read()
    f = HDR.unpack_from(data, 0)
    magic, ver, count, total, crc, name = f[:6]
    rpm, ncv, cvblob = f[6:15], f[15], f[17]
    if magic != MAGIC:
        raise SystemExit("not a sound pack")
    ok = (zlib.crc32(data[HDR.size:total]) & 0xFFFFFFFF) == crc
    print(f"set '{name.rstrip(bytes(1)).decode()}', {count} sounds, {total} bytes, crc {'ok' if ok else 'BAD'}")
    print(f"  rpm table: {list(rpm)}" + ("  (decoder default)" if not any(rpm) else ""))
    for k in range(ncv):
        cv, val, _ = struct.unpack_from("<HBB", cvblob, 4 * k)
        print(f"  CV{cv} = {val}")
    for i in range(count):
        n, fmt, idx0, rate, off, samples, pred0, _ = ENTRY.unpack_from(data, HDR.size + i * ENTRY.size)
        print(f"  {n.rstrip(bytes(1)).decode():24s} {'pcm16' if fmt == 1 else 'adpcm'} {rate} Hz "
              f"{samples / rate:6.2f} s  @{off}")


def find_port():
    from serial.tools import list_ports
    for p in list_ports.comports():
        if p.vid == 0x303A:  # Espressif native USB
            return p.device
    ports = [p.device for p in list_ports.comports()]
    if len(ports) == 1:
        return ports[0]
    raise SystemExit(f"could not pick a serial port, use --port (found: {ports})")


def upload(path, port, chunk=1024):
    import serial
    data = open(path, "rb").read()
    port = port or find_port()
    crc = zlib.crc32(data) & 0xFFFFFFFF
    print(f"uploading {len(data)} bytes to {port}")
    s = serial.Serial()
    s.port, s.baudrate, s.timeout = port, 115200, 10
    s.dtr = s.rts = False  # don't reset the ESP32-C3 through its USB serial
    s.open()
    with s:
        time.sleep(0.3)
        s.reset_input_buffer()
        s.write(f"\nsndupload {len(data)} {crc:08x}\n".encode())

        def expect(prefix, timeout=30):
            end = time.time() + timeout
            while time.time() < end:
                line = s.readline().decode(errors="replace").strip()
                if not line:
                    continue
                if line.startswith("ERR"):
                    raise SystemExit(f"decoder: {line}")
                if line.startswith(prefix):
                    return line
            raise SystemExit(f"timeout waiting for '{prefix}'")

        expect("READY")
        sent, t0 = 0, time.time()
        while sent < len(data):
            part = data[sent:sent + chunk]
            s.write(part)
            sent += len(part)
            expect("OK", timeout=15)
            if sent % (64 * 1024) < chunk or sent == len(data):
                rate = sent / max(time.time() - t0, 0.001) / 1024
                print(f"\r  {sent * 100 // len(data):3d}%  {rate:5.0f} KB/s", end="", flush=True)
        print("\n  verifying...")
        line = expect("DONE", timeout=120)
        print(f"  {line}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    b = sub.add_parser("build")
    b.add_argument("folder")
    b.add_argument("-o", "--out", required=True)
    b.add_argument("--format", choices=["pcm16", "adpcm"], default="pcm16")
    b.add_argument("--name", default=None)
    i = sub.add_parser("info")
    i.add_argument("pack")
    u = sub.add_parser("upload")
    u.add_argument("pack")
    u.add_argument("--port")
    a = ap.parse_args()
    if a.cmd == "build":
        build(a.folder, a.out, a.format, a.name)
    elif a.cmd == "info":
        info(a.pack)
    else:
        upload(a.pack, a.port)


if __name__ == "__main__":
    main()
