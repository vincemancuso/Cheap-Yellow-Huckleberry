// Dump the decoded pixels, palette colors, character widths and alpha masks.
// The reference digest was captured from the uncompressed 2.1 assets.
#include "device_stubs.h"
#include "night.h"

template<size_t N, size_t P>
void plate(const uint8_t (&data)[N], const uint16_t (&palette)[P], int height) {
  Night::Reader ids(data), colors(data);
  uint16_t row[320];
  fwrite(palette, sizeof palette, 1, stdout);
  for (int y = 0; y < height; ++y) {
    colors.colors(row, 320, palette);
    for (uint16_t color : row) {
      const auto id = ids.next();
      assert(id < P && color == palette[id]);
      putchar(id);
    }
  }
}

int main() {
  using namespace Art;
  plate(diaper, diaperPal, 480);
  plate(feed, feedPal, 480);
  plate(Art::sleep, sleepPal, 480);
  plate(nursing, nursingPal, 206);
  plate(timerControls, timerControlsPal, 151);
  plate(priority, priorityPal, 54);
  plate(back, backPal, 47);
  plate(cream, creamPal, 47);
  for (const auto &font : Night::fonts) {
    fwrite(font.width, 1, 95, stdout);
    for (int k = 0; k < 95; ++k) {
      const auto start = font.pixels + font.offset[k];
      Night::Reader glyph(start);
      for (int y = 0; y < font.h; ++y) {
        Night::Reader clipped(start);
        clipped.skip(y * font.width[k]);
        for (int x = 0; x < font.width[k]; ++x) {
          const auto a = glyph.next();
          assert(a == clipped.next());
          putchar(a);
        }
      }
    }
  }
}
