"""Cook eight local body packs into a separate .bcn-cache. Original packs are read-only."""
import argparse
import io
import math
import pathlib
import struct
import subprocess
import sys
import tempfile
import os

ROOT = pathlib.Path(__file__).resolve().parents[2]
import xxhash

AGENTS = ("chamber", "cypher", "iso", "jett", "neon", "raze", "reyna", "smonk")
HEADER = struct.Struct("<8sIQQQ")


def check(ok, detail):
    if not ok:
        raise ValueError(detail)


def parse(data):
    check(len(data) >= 92, "short pack")
    magic, version, key, size, checksum = HEADER.unpack_from(data)
    check((magic, version, size) == (b"AIMVALPK", 1, len(data) - 36), "invalid pack header")
    h = xxhash.xxh3_64(struct.pack("<Q", key))
    v = memoryview(data)
    h.update(v[36:])
    check(h.intdigest() == checksum and data[36:76] == bytes(40), "checksum or scene tables")
    at = 76

    def num(fmt):
        nonlocal at
        st = struct.Struct("<" + fmt)
        result = st.unpack_from(v, at)
        at += st.size
        return result

    def block():
        nonlocal at
        n, = num("Q")
        check(n <= len(data) - at, "invalid block size")
        at += n
        return v[at-n:at]

    blobs, = num("Q")
    for _ in range(blobs):
        block()
        block()
    prefix = v[36:at]
    images = []
    count, = num("Q")
    check(0 < count <= 64, "unexpected local agent image count")
    for _ in range(count):
        name = bytes(block())
        fmt, color, mips = num("BBQ")
        check(fmt in (0, 1) and color <= 1 and 1 <= mips <= 15, "invalid image descriptor")
        levels = []
        for i in range(mips):
            w, h = num("II")
            b = block()
            check(0 < w <= 16384 and 0 < h <= 16384, "invalid mip size")
            expected = 4*w*h if fmt == 0 else ((w+3)//4)*((h+3)//4)*16
            check(len(b) == expected, "mip byte count")
            if i:
                pw, ph = levels[-1][:2]
                check((w, h) == (max(1, pw//2), max(1, ph//2)), "mip dimensions")
            levels.append((w, h, b))
        images.append((name, fmt, color, levels))
    check(at == len(data), "trailing bytes")
    return key, checksum, prefix, images


def write_input(path, w, h, pixels, color):
    d = [0]*31
    d[:7] = [124, 0x100f, h, w, w*4, 0, 1]
    d[18:21] = [32, 4, int.from_bytes(b"DX10", "little")]
    d[26] = 0x1000
    with path.open("wb") as file:
        file.write(b"DDS " + struct.pack("<31I5I", *d, 29 if color else 28, 3, 0, 1, 0))
        file.write(pixels)


def compressed(exe, work, w, h, pixels, color):
    src = work / "atlas.dds"
    out = work / "out" / "atlas.dds"
    write_input(src, w, h, pixels, color)
    args = [str(exe), "-nologo", "-y", "-dx10", "-sepalpha", "-m", "0", "-f",
            "BC7_UNORM_SRGB" if color else "BC7_UNORM", "-o", str(out.parent), str(src)]
    try:
        log = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, check=False)
        if log.returncode:
            raise RuntimeError(log.stdout.decode(errors="replace")[-1800:])
        raw = out.read_bytes()
        check(raw[:4] == b"DDS " and raw[84:88] == b"DX10", "expected DX10 DDS")
        height, width = struct.unpack_from("<II", raw, 12)
        n, = struct.unpack_from("<I", raw, 28)
        dxgi, dimension, _, array, _ = struct.unpack_from("<5I", raw, 128)
        check((width, height, n, dxgi, dimension, array) ==
              (w, h, max(w, h).bit_length(), 99 if color else 98, 3, 1), "texconv output mismatch")
        at = 148
        levels = []
        for _ in range(n):
            size = ((w+3)//4)*((h+3)//4)*16
            levels.append((w, h, memoryview(raw)[at:at+size]))
            at += size
            w, h = max(1, w//2), max(1, h//2)
        check(at == len(raw), "DDS payload length")
        return levels
    finally:
        src.unlink(missing_ok=True)
        out.unlink(missing_ok=True)


def validate(source, output):
    _, fingerprint, prefix, originals = parse(source)
    key, _, after, cooked = parse(output)
    check(key == fingerprint and prefix == after and len(originals) == len(cooked),
          "changed metadata, meshes, animations or source identity")
    for (name, fmt, color, orig), (cname, cfmt, ccolor, tex) in zip(originals, cooked):
        check(fmt == 0 and cfmt == 1 and len(orig) == 1 and color == ccolor and name == cname,
              "changed texture identity")
        check(orig[0][:2] == tex[0][:2] and tex[-1][:2] == (1, 1) and
              len(tex) == max(orig[0][:2]).bit_length(), "incomplete mip chain")


def quality(source, output, agent):
    # Decode just the top mip; compare all base pixels, bounded batches of rows.
    from PIL import Image
    import numpy as np
    validate(source, output)
    _, _, _, originals = parse(source)
    _, _, _, cooked = parse(output)
    for (name, _, color, orig), (_, _, _, encoded) in zip(originals, cooked):
        w, h, pix = orig[0]
        bc = encoded[0][2]
        hdr = [0]*31
        hdr[:7] = [124, 0x81007, h, w, len(bc), 0, 1]
        hdr[18:21] = [32, 4, int.from_bytes(b"DX10", "little")]
        hdr[26] = 0x1000
        data = b"DDS " + struct.pack("<31I5I", *hdr, 99 if color else 98, 3, 0, 1, 0) + bytes(bc)
        im = np.asarray(Image.open(io.BytesIO(data)).convert("RGBA"))
        ref = np.frombuffer(pix, dtype=np.uint8).reshape(h, w, 4)
        mse = np.zeros(4, dtype=np.float64)
        alpha_delta = angle = 0.
        normal = name == b"normal"
        for y in range(0, h, 32):
            a = ref[y:y+32].astype(np.float32)/255
            b = im[y:y+32].astype(np.float32)/255
            mse += np.sum((a-b)**2, axis=(0, 1), dtype=np.float64)
            alpha_delta += int((b[:,:,3] >= .5).sum()) - int((a[:,:,3] >= .5).sum())
            if normal:
                na = 2*a[:,:,:3]-1
                nb = 2*b[:,:,:3]-1
                cos = (na*nb).sum(axis=2) / np.maximum(1e-8, np.linalg.norm(na,axis=2)*np.linalg.norm(nb,axis=2))
                angle += np.degrees(np.arccos(np.clip(cos,-1,1))).sum(dtype=np.float64)
        psnr = lambda x: float("inf") if x == 0 else -10*math.log10(x/(w*h))
        msg = (f"{agent}/{name.decode()}: RGB {psnr(mse[:3].mean()):.2f}dB "
               f"alpha {psnr(mse[3]):.2f}dB coverage_delta {100*alpha_delta/(w*h):+.4f}pp")
        if normal: msg += f" normal_mean {angle/(w*h):.3f}deg"
        print(msg, flush=True)


def cook(file, dest, tool, work):
    source = file.read_bytes()
    _, fingerprint, prefix, images = parse(source)
    dest.parent.mkdir(exist_ok=True)
    fd, pending = tempfile.mkstemp(prefix=file.stem+"-", suffix=".tmp", dir=dest.parent)
    try:
        with os.fdopen(fd, "w+b") as f:
            f.write(bytes(36))
            f.write(prefix)
            f.write(struct.pack("<Q", len(images)))
            for name, fmt, color, levels in images:
                check(fmt == 0 and len(levels) == 1, "input is not stock RGBA8")
                w, h, pixels = levels[0]
                result = compressed(tool, work, w, h, pixels, color)
                f.write(struct.pack("<Q", len(name)) + name + struct.pack("<BBQ", 1, color, len(result)))
                for a, b, blob in result:
                    f.write(struct.pack("<IIQ", a, b, len(blob)))
                    f.write(blob)
            size = f.tell()-36
            f.seek(36)
            digest = xxhash.xxh3_64(struct.pack("<Q", fingerprint))
            while chunk := f.read(1024*1024):
                digest.update(chunk)
            f.seek(0)
            f.write(HEADER.pack(b"AIMVALPK", 1, fingerprint, size, digest.intdigest()))
        validate(source, pathlib.Path(pending).read_bytes())
        os.replace(pending, dest)
    finally:
        pathlib.Path(pending).unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--content", type=pathlib.Path, default=ROOT / "assets-local/content")
    parser.add_argument("--texconv", type=pathlib.Path)
    parser.add_argument("--check", action="store_true", help="validate only; needs no encoder")
    parser.add_argument("--quality", action="store_true", help="compare decoded BC7 base mip after validation")
    parser.add_argument("--agent", choices=AGENTS, action="append")
    args = parser.parse_args()
    if not args.check and (not args.texconv or not args.texconv.is_file()):
        parser.error("provide an existing Microsoft texconv via --texconv")
    folder = args.content / "agents"
    with tempfile.TemporaryDirectory(prefix="openvaim-agent-") as tmp:
        work = pathlib.Path(tmp)
        (work / "out").mkdir()
        for agent in args.agent or AGENTS:
            src = folder / (agent+"-local.pack")
            dest = folder / ".bcn-cache" / src.name
            if args.check:
                validate(src.read_bytes(), dest.read_bytes())
            else:
                cook(src, dest, args.texconv.resolve(), work)
            print(f"{agent}: {src.stat().st_size} -> {dest.stat().st_size} bytes", flush=True)
            if args.quality: quality(src.read_bytes(), dest.read_bytes(), agent)


if __name__ == "__main__":
    main()
