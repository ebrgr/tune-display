#include <JPEGDEC.h>

#include <new>

#include "shrink.h"

static int jpegBlock(JPEGDRAW *draw) {
  Shrink &shrink = *static_cast<Shrink *>(draw->pUser);
  for (int y = 0; y < draw->iHeight; y++) {
    for (int x = 0; x < draw->iWidth; x++) {
      addPixel(shrink, draw->x + x, draw->y + y,
               draw->pPixels[y * draw->iWidth + x]);
    }
  }
  return 1;
}

const char *showJpeg(const uint8_t *data, size_t size) {
  void *memory = ps_malloc(sizeof(JPEGDEC));
  if (!memory) return "out_of_memory";
  JPEGDEC *jpeg = new (memory) JPEGDEC();
  const char *error = "decode_failed";
  Shrink *shrink = nullptr;
  if (jpeg->openRAM(const_cast<uint8_t *>(data), size, jpegBlock) == 1) {
    const int width = jpeg->getWidth();
    const int height = jpeg->getHeight();
    int divisor = 1, option = 0;
    // Progressive files only decode at one eighth; others use the largest
    // reduction that still leaves at least the panel size.
    if (jpeg->getJPEGType() == JPEG_MODE_PROGRESSIVE) {
      divisor = 8;
      option = JPEG_SCALE_EIGHTH;
    } else {
      for (const int step : {8, 4, 2}) {
        if (min(width, height) / step >= kPanelSize) {
          divisor = step;
          option = step == 8   ? JPEG_SCALE_EIGHTH
                   : step == 4 ? JPEG_SCALE_QUARTER
                               : JPEG_SCALE_HALF;
          break;
        }
      }
    }
    if (width / divisor > kMaxSide || height / divisor > kMaxSide ||
        min(width, height) < divisor) {
      error = "image_too_large";
    } else if (!(shrink = newShrink(width / divisor, height / divisor))) {
      error = "out_of_memory";
    } else {
      jpeg->setPixelType(RGB565_LITTLE_ENDIAN);
      jpeg->setUserPointer(shrink);
      if (jpeg->decode(0, 0, option) == 1) {
        showShrunk(*shrink);
        error = nullptr;
      }
    }
    jpeg->close();
  }
  free(shrink);
  free(memory);
  return error;
}
