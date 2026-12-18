#include <PNGdec.h>

#include <new>

#include "shrink.h"

struct PngJob {
  PNG *png;
  Shrink *shrink;
  uint16_t line[kMaxSide];
};

static int pngLine(PNGDRAW *draw) {
  PngJob &job = *static_cast<PngJob *>(draw->pUser);
  job.png->getLineAsRGB565(draw, job.line, PNG_RGB565_LITTLE_ENDIAN, 0);
  for (int x = 0; x < draw->iWidth; x++) {
    addPixel(*job.shrink, x, draw->y, job.line[x]);
  }
  return 1;  // keep decoding
}

const char *showPng(const uint8_t *data, size_t size) {
  // Both objects are large: keep them out of the stack and internal RAM.
  void *memory = ps_malloc(sizeof(PNG));
  PngJob *job = static_cast<PngJob *>(ps_calloc(1, sizeof(PngJob)));
  const char *error = "out_of_memory";
  if (memory && job) {
    job->png = new (memory) PNG();
    error = "decode_failed";
    if (job->png->openRAM(const_cast<uint8_t *>(data), size, pngLine) ==
        PNG_SUCCESS) {
      const int width = job->png->getWidth();
      const int height = job->png->getHeight();
      if (width > kMaxSide || height > kMaxSide) {
        error = "image_too_large";
      } else if (!(job->shrink = newShrink(width, height))) {
        error = "out_of_memory";
      } else if (job->png->decode(job, 0) == PNG_SUCCESS) {
        showShrunk(*job->shrink);
        error = nullptr;
      }
    }
  }
  if (job) free(job->shrink);
  free(job);
  free(memory);
  return error;
}
