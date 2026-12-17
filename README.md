# make-bad-apple

Convert video frames into 1-bit `u8g2` page-packed, RLE-compressed C/C++ headers (`bad_apple.h`) for embedded monochrome OLED displays (such as `128x64` SH1106 or SSD1306 panels) on resource-constrained microcontrollers like the ESP32-C3.

Instead of decoding video or reading files at runtime on the microcontroller, `make-bad-apple` bakes the processed frames directly into static C arrays so your firmware can decode and render them straight from flash memory.

---

## Table of Contents

* [How It Works](#how-it-works)
* [Requirements](#requirements)
* [Installation](#installation)
* [Usage](#usage)
* [Adding `bad_apple.h` to Your Arduino Project](#adding-bad_appleh-to-your-arduino-project)
* [Generated Output (`bad_apple.h`)](#generated-output-bad_appleh)
* [RLE & Frame Buffer Format](#rle--frame-buffer-format)
* [Memory & Sizing Considerations](#memory--sizing-considerations)
* [Example ESP32 / C++ Decoder Concept](#example-esp32--c-decoder-concept)
* [Cleanup & Workflow Tips](#cleanup--workflow-tips)
* [Limitations](#limitations)

---

<p align="center">
  <img src="preview.gif" alt="Bad Apple 128x64 OLED preview" width="720" />
</p>

## How It Works

`make_bad_apple.py` runs an offline preprocessing and asset-baking pipeline:

1. **Frame Extraction, Scaling & Padding (`ffmpeg`):**

   * Starts from `0` seconds (`-ss 0`) and extracts up to `<duration_sec>` (`-t <duration_sec>`).
   * Samples at the requested frame rate (`fps=<fps>`).
   * Scales the video to fit inside `128x64` while keeping the original aspect ratio (`force_original_aspect_ratio=decrease`), padding any remaining area with solid black (`pad=128:64:(ow-iw)/2:(oh-ih)/2:black`).
   * Saves temporary PNG frames to `_ba_frames/frame_0001.png`, `frame_0002.png`, and so on.

2. **1-Bit Monochrome Thresholding (`Pillow`):**

   * Loads each PNG, converts it to 8-bit grayscale (`L`), and applies a hard threshold at intensity `128` (values `>= 128` become `255` / white; values `< 128` become `0` / black) in `1`-bit mode.

3. **`u8g2` Page-Buffer Packing:**

   * Converts each `128x64` frame into a `1024`-byte buffer (`128` columns × `8` vertical 8-pixel pages).
   * Within each page (`page` from `0` to `7`) and column `x` (`0` to `127`), bit `b` (`0` to `7`) corresponds to pixel row `y = page * 8 + b`. Non-zero pixels set bit `1 << b`.

4. **Run-Length Encoding (RLE):**

   * Scans the `1024`-byte packed frame buffer sequentially and encodes runs of identical bytes as `(run_length, byte_value)` pairs.
   * Each run is capped at `255` bytes so `run_length` fits in a single `uint8_t`. High-contrast silhouette animations like *Bad Apple!!* typically compress well with RLE because large regions share identical byte values.

5. **C Header Baking (`bad_apple.h`):**

   * Concatenates all encoded frame blobs into a single byte stream (`BA_RLE_DATA`) while recording the byte offset where each frame starts (`BA_OFFSETS`).
   * Writes a self-contained `bad_apple.h` header file in the working directory.

---

## Requirements

* **Python 3** (Python 3.8+ recommended)
* **`Pillow` (`PIL`)** library
* **`ffmpeg`** installed and available on your system `PATH`

---

## Installation

Clone or download the repository, then install Pillow:

```bash
git clone https://github.com/kyotoisnotreal/make-bad-apple
cd make-bad-apple
pip install Pillow
```

Verify that `ffmpeg` is accessible from your terminal:

```bash
ffmpeg -version
```

---

## Usage

All three positional arguments (`<video_path>`, `<fps>`, `<duration_sec>`) are currently required:

```bash
python make_bad_apple.py <video_path> <fps> <duration_sec>
```

### Arguments

| Argument | Type | Description |
| :--- | :--- | :--- |
| `<video_path>` | string | Path to the input video file (e.g., `bad_apple.mp4`). |
| `<fps>` | integer | Target frames per second to sample during extraction (e.g., `12`). |
| `<duration_sec>` | integer | Duration in seconds to extract starting from `0:00` (e.g., `30`). |

### Examples

Extract 30 seconds at 12 FPS (`360` target frames):

```bash
python make_bad_apple.py bad_apple.mp4 12 30
```

Extract 15 seconds at 10 FPS (`150` target frames):

```bash
python make_bad_apple.py bad_apple.mp4 10 15
```

---

## Adding `bad_apple.h` to Your Arduino Project

Once `bad_apple.h` is generated, bring it into your Arduino sketch folder so your firmware can include it:

1. **Copy `bad_apple.h` into your sketch directory:** Place `bad_apple.h` directly inside the same folder as your main `.ino` file (for example, `my_bad_apple_player/bad_apple.h` next to `my_bad_apple_player/my_bad_apple_player.ino`).
2. **Open or reload the project in Arduino IDE:** When `bad_apple.h` is in the sketch folder, Arduino IDE automatically picks it up and shows it as a tab in the editor.
3. **Include it in your `.ino` file:** Add `#include "bad_apple.h"` (using double quotes, not angle brackets) near the top of your sketch:

```cpp
#include "bad_apple.h"
```

---

## Generated Output (`bad_apple.h`)

Running the script generates `bad_apple.h` containing:

* `BA_FPS` (`uint16_t`) — The frame rate passed to the generator.
* `BA_FRAME_COUNT` (`uint16_t`) — Number of frames actually read and encoded (`<= fps * duration_sec` if the source video ends earlier).
* `BA_DATA_SIZE` (`uint32_t`) — Total length in bytes of `BA_RLE_DATA`.
* `BA_OFFSETS[]` (`const uint32_t[]`) — Byte offset into `BA_RLE_DATA` where frame `i` begins (`0 <= i < BA_FRAME_COUNT`).
* `BA_RLE_DATA[]` (`const uint8_t[]`) — Packed RLE byte stream for all encoded frames.

---

## RLE & Frame Buffer Format

Each frame's RLE stream consists of alternating `uint8_t` pairs:

```text
[run_length_0, value_0, run_length_1, value_1, ...]
```

* `run_length` is in `1..255` (number of consecutive identical bytes in the unpacked `1024`-byte `u8g2` page buffer).
* `value` is the `uint8_t` page byte (`0x00..0xFF`).
* Decoding a single frame stops once `1024` bytes have been reconstructed into your display/page buffer.

---

## Memory & Sizing Considerations

Because `BA_RLE_DATA` and `BA_OFFSETS` are compiled directly into your firmware image:

* **Flash size matters:** Even when RLE reduces data size compared to raw `1024`-byte frames, long durations or high FPS can produce large arrays. Check your microcontroller's flash partition layout and available flash space before flashing.
* **RAM stays small:** Decoding one frame at a time into a `1024`-byte buffer keeps RAM usage low and predictable compared to storing uncompressed frames in RAM.
* **Tune `fps` and `duration_sec`:** Lowering `fps` (for example, `10`–`15` FPS instead of `30` FPS) or trimming `<duration_sec>` significantly reduces `bad_apple.h` size and compile times.

---

## Example ESP32 / C++ Decoder Concept

Below is a minimal conceptual example showing how firmware can read a frame's RLE slice from `BA_RLE_DATA` using `BA_OFFSETS`:

```cpp
#include <stdint.h>
#include "bad_apple.h"

static constexpr size_t FRAME_BYTES = 128 * 8; // 1024 bytes for 128x64 page buffer

void decodeFrame(uint16_t frameIndex, uint8_t* outBuf) {
  if (frameIndex >= BA_FRAME_COUNT) return;

  uint32_t pos = BA_OFFSETS[frameIndex];
  size_t written = 0;

  while (written < FRAME_BYTES && pos + 1 < BA_DATA_SIZE) {
    uint8_t run = BA_RLE_DATA[pos++];
    uint8_t val = BA_RLE_DATA[pos++];

    for (uint8_t i = 0; i < run && written < FRAME_BYTES; i++) {
      outBuf[written++] = val;
    }
  }
}
```

---

## Cleanup & Workflow Tips

* **Temporary frames:** Extracted PNGs are placed in `_ba_frames/`. Delete that directory when you no longer need the intermediate frames (and consider adding `_ba_frames/` and `bad_apple.h` to `.gitignore` if you only want the generator script tracked in Git).
* **Integer arguments:** Pass whole numbers for `<fps>` and `<duration_sec>`, as the script parses both with `int(...)`.
* **Audio is not included:** This pipeline only processes video frames into a display header; audio (such as PWM playback on a microcontroller) is handled separately in your firmware.

---

## Limitations

* All three CLI arguments (`<video_path>`, `<fps>`, `<duration_sec>`) are required.
* Fixed output resolution of `128x64` and `1`-bit thresholding at `128`.
* Simple RLE without dictionary/LZ compression may be less compact on noisy or dithered frames than on clean black-and-white silhouettes.
