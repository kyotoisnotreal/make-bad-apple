import subprocess
import sys
from pathlib import Path
from PIL import Image

if len(sys.argv) < 4:
    print("Usage: python make_bad_apple.py [video.mp4] [fps] [duration]")
    sys.exit(1)

video_path = sys.argv[1]
fps = int(sys.argv[2])
duration_sec = int(sys.argv[3])
total_frames = fps * duration_sec

tmp_dir = Path("_ba_frames")
tmp_dir.mkdir(exist_ok=True)

cmd = [
    "ffmpeg", "-y",
    "-ss", "0", "-t", str(duration_sec),
    "-i", video_path,
    "-vf", f"fps={fps},scale=128:64:force_original_aspect_ratio=decrease,pad=128:64:(ow-iw)/2:(oh-ih)/2:black",
    str(tmp_dir / "frame_%04d.png")
]
subprocess.run(cmd, check=True)

def image_to_u8g2_buffer(img_path: Path) -> bytes:
    img = Image.open(img_path).convert("L").point(lambda x: 255 if x >= 128 else 0, mode="1")
    px = img.load()
    buf = bytearray(128 * 8)
    for page in range(8):
        for x in range(128):
            byte_val = 0
            for bit in range(8):
                y = page * 8 + bit
                if px[x, y] != 0:
                    byte_val |= (1 << bit)
            buf[page * 128 + x] = byte_val
    return bytes(buf)

def rle_encode(data: bytes) -> bytes:
    out = bytearray()
    i = 0
    n = len(data)
    while i < n:
        val = data[i]
        run = 1
        while i + run < n and data[i + run] == val and run < 255:
            run += 1
        out.append(run)
        out.append(val)
        i += run
    return bytes(out)

frame_blobs = []
offsets = []
cursor = 0

for idx in range(1, total_frames + 1):
    p = tmp_dir / f"frame_{idx:04d}.png"
    if not p.exists():
        break
    raw = image_to_u8g2_buffer(p)
    enc = rle_encode(raw)
    offsets.append(cursor)
    frame_blobs.append(enc)
    cursor += len(enc)

all_bytes = b"".join(frame_blobs)
actual_frames = len(frame_blobs)

out_h = Path("bad_apple.h")
with out_h.open("w", encoding="utf-8") as f:
    f.write("#pragma once\n#include <stdint.h>\n\n")
    f.write(f"static constexpr uint16_t BA_FPS = {fps};\n")
    f.write(f"static constexpr uint16_t BA_FRAME_COUNT = {actual_frames};\n")
    f.write(f"static constexpr uint32_t BA_DATA_SIZE = {len(all_bytes)};\n\n")

    f.write("static const uint32_t BA_OFFSETS[] = {\n  ")
    f.write(", ".join(str(o) for o in offsets))
    f.write("\n};\n\n")

    f.write("static const uint8_t BA_RLE_DATA[] = {\n")
    for i in range(0, len(all_bytes), 16):
        chunk = ", ".join(f"0x{b:02X}" for b in all_bytes[i:i+16])
        f.write(f"  {chunk},\n")
    f.write("};\n")

print(f"Done: {actual_frames} frames, compressed size: {len(all_bytes)} bytes -> {out_h}")
