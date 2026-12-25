#include "PoemDisplay.h"

namespace {
// 2 = upright in the enclosure with the ribbon cable on the RIGHT (HARDWARE.md §4).
const uint8_t PANEL_ROTATION = 2;

// The converter keeps a 16 x 8 px area clear for the battery glyph, top
// right. These two numbers must match BATTERY_GLYPH in tools/render_poems.py.
const int16_t GLYPH_X = 275;
const int16_t GLYPH_Y = 5;

// The date box, just left of the glyph. Must match DATE_BOX in
// tools/render_poems.py (x = 275 - 4 - 40, y = 5 - 1).
const int16_t DATE_X = 231;
const int16_t DATE_Y = 4;
}  // namespace

PoemDisplay::PoemDisplay(int8_t dcPin, int8_t resetPin, int8_t csPin,
                         int8_t sramCsPin, int8_t busyPin, SPIClass &spi)
  : panel_(dcPin, resetPin, csPin, sramCsPin, busyPin, &spi) {}

void PoemDisplay::begin(bool coldStart) {
  if (!coldStart) cooldown_.markElapsed();
  panel_.begin(THINKINK_MONO);
  panel_.setRotation(PANEL_ROTATION);
}

void PoemDisplay::drawPoem(PoemBitmap &bitmap) {
  panel_.clearBuffer();
  // The bitmap is deliberately non-const: a uint8_t* selects GFX's RAM
  // overload of drawBitmap rather than the PROGMEM one (HARDWARE.md §4.6).
  panel_.drawBitmap(0, 0, bitmap.data, PoemBitmap::WIDTH, PoemBitmap::HEIGHT, EPD_BLACK);
}

void PoemDisplay::drawBatteryGlyph(const BatteryReading &battery) {
  if (!battery.known) return;
  panel_.drawRect(GLYPH_X, GLYPH_Y, 14, 8, EPD_BLACK);          // body
  panel_.fillRect(GLYPH_X + 14, GLYPH_Y + 2, 2, 4, EPD_BLACK);  // terminal
  int16_t fill = battery.percent / 10;                          // 0..10 px: one pixel per 10 %
  if (fill > 0) panel_.fillRect(GLYPH_X + 2, GLYPH_Y + 2, fill, 4, EPD_BLACK);
}

void PoemDisplay::drawDate(DateBitmap &date) {
  // Non-const for the same reason as drawPoem(): the RAM overload.
  panel_.drawBitmap(DATE_X, DATE_Y, date.data, DateBitmap::WIDTH, DateBitmap::HEIGHT, EPD_BLACK);
}

void PoemDisplay::drawError(const char *message) {
  panel_.clearBuffer();
  panel_.setTextSize(2);  // GFX's built-in 6 x 8 font, doubled
  panel_.setTextColor(EPD_BLACK);
  panel_.setTextWrap(false);

  int16_t x, y;
  uint16_t w, h;
  panel_.getTextBounds(message, 0, 0, &x, &y, &w, &h);
  panel_.setCursor((panel_.width() - w) / 2, (panel_.height() - h) / 2);
  panel_.print(message);
}

bool PoemDisplay::refresh() {
  if (!canRefresh()) return false;
  panel_.display();  // ~2.5 s: a fixed delay, BUSY is not wired (§4.4)
  cooldown_.restart();
  return true;
}
