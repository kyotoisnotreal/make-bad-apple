#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>


static constexpr int I2C_SDA = 0; // TODO: change this pin to your desired GPIO
static constexpr int I2C_SCL = 1; // TODO: change this pin to your desired GPIO

U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, /* reset = */ U8X8_PIN_NONE);

#if __has_include("bad_apple.h")
  #include "bad_apple.h"
  static constexpr bool HAS_REAL_VIDEO = true;
#else
  static constexpr bool HAS_REAL_VIDEO = false;
  static constexpr uint16_t BA_FPS = 12;
  static constexpr uint16_t BA_FRAME_COUNT = 1;
  static constexpr uint32_t BA_DATA_SIZE = 2;
  static const uint32_t BA_OFFSETS[] = {0};
  static const uint8_t BA_RLE_DATA[] = {255, 0x00};
#endif

static constexpr size_t U8G2_BUF_BYTES = 128 * 8;

static void drawBrandingOverlay() {
  u8g2.setDrawColor(1);
  u8g2.setFontMode(0);
  u8g2.setFont(u8g2_font_4x6_tr);
  u8g2.setFontDirection(1);

  u8g2.drawStr(6, 4, "kyotoisnotreal");
  u8g2.drawStr(114, 14, "kyoto.hu");

  u8g2.setFontDirection(0);
}

static void decodeRleFrame(uint16_t frameIndex, uint8_t* dstBuf) {
  if (frameIndex >= BA_FRAME_COUNT) return;

  size_t pos = BA_OFFSETS[frameIndex];
  size_t outIdx = 0;

  while (outIdx < U8G2_BUF_BYTES && (pos + 1) < BA_DATA_SIZE) {
    uint8_t runLen = BA_RLE_DATA[pos++];
    uint8_t val = BA_RLE_DATA[pos++];

    for (uint8_t i = 0; i < runLen && outIdx < U8G2_BUF_BYTES; i++) {
      dstBuf[outIdx++] = val;
    }
  }

  while (outIdx < U8G2_BUF_BYTES) {
    dstBuf[outIdx++] = 0x00;
  }
}

void setup() {
  Serial.begin(115200);
  Wire.begin(I2C_SDA, I2C_SCL);
  Wire.setClock(400000);

  u8g2.begin();
  

  if (!HAS_REAL_VIDEO) {
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.drawStr(4, 24, "Missing:");
    u8g2.drawStr(4, 40, "bad_apple.h");
    u8g2.sendBuffer();
    delay(2000);
  }
}

void loop() {
  static uint16_t currentFrame = 0;
  static uint32_t lastFrameMs = 0;

  const uint32_t frameIntervalMs = 1000UL / BA_FPS;
  uint32_t now = millis();

  if (now - lastFrameMs >= frameIntervalMs) {
    lastFrameMs = now;

    uint8_t* buf = u8g2.getBufferPtr();
    if (buf != nullptr) {
      decodeRleFrame(currentFrame, buf);
      drawBrandingOverlay();
      u8g2.sendBuffer();
    }

    currentFrame++;
    if (currentFrame >= BA_FRAME_COUNT) {
      currentFrame = 0;
    }
  }
}
