#include "media.h"

#include <JPEGDEC.h>
#include <PNGdec.h>
#include <webp/decode.h>
#include <webp/demux.h>

#include <new>

#include "panel.h"

static constexpr int kMaxSide = 1000;  // largest source image accepted by URL
static constexpr uint32_t kMinFrameMs = 20;
static constexpr uint32_t kDefaultFrameMs = 100;  // for files that say 0

static uint8_t frameBuffer[kPanelSize * kPanelSize * 4];

static WebPAnimDecoder *animation = nullptr;
static int previousStamp = 0;  // end time of the frame on screen, in the file
static uint32_t frameStartedAt = 0;
static uint32_t frameMs = 0;

const char *mediaType(const uint8_t *data, size_t size) {
  if (size > 12 && !memcmp(data, "RIFF", 4) && !memcmp(data + 8, "WEBP", 4)) {
    return "image/webp";
  }
  if (size > 8 && !memcmp(data, "\x89PNG", 4)) return "image/png";
  if (size > 3 && data[0] == 0xFF && data[1] == 0xD8) return "image/jpeg";
  return "application/octet-stream";
}

static WebPAnimDecoder *openAnimation(const uint8_t *data, size_t size) {
  WebPAnimDecoderOptions options;
  if (!WebPAnimDecoderOptionsInit(&options)) return nullptr;
  options.color_mode = MODE_RGBA;
  options.use_threads = 0;
  const WebPData file = {data, size};
  return WebPAnimDecoderNew(&file, &options);
}

// Decodes and shows the next frame, rewinding at the end of the loop.
static bool nextFrame() {
  if (!WebPAnimDecoderHasMoreFrames(animation)) {
    WebPAnimDecoderReset(animation);
    previousStamp = 0;
  }
  uint8_t *canvas = nullptr;
  int stamp = 0;
  if (!WebPAnimDecoderGetNext(animation, &canvas, &stamp)) return false;
  const int duration = stamp - previousStamp;
  previousStamp = stamp;
  frameMs = duration <= 10 ? kDefaultFrameMs
                           : max((uint32_t)duration, kMinFrameMs);
  frameStartedAt = millis();
  panelShow(canvas);
  return true;
}

void mediaStop() {
  if (animation) WebPAnimDecoderDelete(animation);
  animation = nullptr;
}

void mediaLoop() {
  if (!animation || millis() - frameStartedAt < frameMs) return;
  if (!nextFrame()) mediaStop();  // keep the last good frame
}

const char *mediaProbeUpload(const uint8_t *data, size_t size) {
  WebPBitstreamFeatures info;
  if (WebPGetFeatures(data, size, &info) != VP8_STATUS_OK) {
    return "invalid_webp";
  }
  if (info.width != kPanelSize || info.height != kPanelSize) {
    return "image_must_be_64x64";
  }
  if (!info.has_animation) {
    return WebPDecodeRGBAInto(data, size, frameBuffer, sizeof(frameBuffer),
                              kPanelSize * 4)
               ? nullptr
               : "decode_failed";
  }
  WebPAnimDecoder *decoder = openAnimation(data, size);
  if (!decoder) return "decode_failed";
  uint8_t *canvas = nullptr;
  int stamp = 0;
  const bool ok = WebPAnimDecoderGetNext(decoder, &canvas, &stamp);
  WebPAnimDecoderDelete(decoder);
  return ok ? nullptr : "decode_failed";
}

const char *mediaShow(const uint8_t *data, size_t size) {
  WebPBitstreamFeatures info;
  if (WebPGetFeatures(data, size, &info) != VP8_STATUS_OK) {
    return "invalid_webp";
  }
  mediaStop();
  if (!info.has_animation) {
    if (!WebPDecodeRGBAInto(data, size, frameBuffer, sizeof(frameBuffer),
                            kPanelSize * 4)) {
      return "decode_failed";
    }
    panelShow(frameBuffer);
    return nullptr;
  }
  animation = openAnimation(data, size);
  previousStamp = 0;
  if (!animation || !nextFrame()) {
    mediaStop();
    return "decode_failed";
  }
  return nullptr;
}

// Area average of the centre square of a source image into 64x64, fed one pixel
// at a time so that PNG and JPEG never need the whole picture in memory.
struct Shrink {
  uint32_t sum[kPanelSize * kPanelSize][3];
  uint16_t count[kPanelSize * kPanelSize];
  int left, top, side;
};

static void addPixel(Shrink &s, int x, int y, uint16_t rgb565) {
  x -= s.left;
  y -= s.top;
  if (x < 0 || y < 0 || x >= s.side || y >= s.side) return;
  // A source smaller than the panel covers several destination pixels.
  const int x0 = x * kPanelSize / s.side;
  const int y0 = y * kPanelSize / s.side;
  const int x1 = max((x + 1) * kPanelSize / s.side, x0 + 1);
  const int y1 = max((y + 1) * kPanelSize / s.side, y0 + 1);
  const uint8_t red = (rgb565 >> 11) * 255 / 31;
  const uint8_t green = ((rgb565 >> 5) & 0x3F) * 255 / 63;
  const uint8_t blue = (rgb565 & 0x1F) * 255 / 31;
  for (int row = y0; row < y1; row++) {
    for (int column = x0; column < x1; column++) {
      const int at = row * kPanelSize + column;
      s.sum[at][0] += red;
      s.sum[at][1] += green;
      s.sum[at][2] += blue;
      s.count[at]++;
    }
  }
}

static Shrink *newShrink(int width, int height) {
  Shrink *s = static_cast<Shrink *>(ps_calloc(1, sizeof(Shrink)));
  if (!s) return nullptr;
  s->side = min(width, height);
  s->left = (width - s->side) / 2;
  s->top = (height - s->side) / 2;
  return s;
}

static void showShrunk(const Shrink &s) {
  for (int at = 0; at < kPanelSize * kPanelSize; at++) {
    const uint32_t count = s.count[at] ? s.count[at] : 1;
    for (int c = 0; c < 3; c++) frameBuffer[at * 4 + c] = s.sum[at][c] / count;
    frameBuffer[at * 4 + 3] = 255;
  }
  mediaStop();
  panelShow(frameBuffer);
}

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

static const char *showPng(const uint8_t *data, size_t size) {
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

static const char *showJpeg(const uint8_t *data, size_t size) {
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

// libwebp crops and scales while decoding.
static const char *showWebpScaled(const uint8_t *data, size_t size) {
  WebPDecoderConfig config;
  if (!WebPInitDecoderConfig(&config) ||
      WebPGetFeatures(data, size, &config.input) != VP8_STATUS_OK) {
    return "invalid_webp";
  }
  const int width = config.input.width;
  const int height = config.input.height;
  if (config.input.has_animation) {
    return width == kPanelSize && height == kPanelSize
               ? "animation_needs_upload"
               : "animation_must_be_64x64";
  }
  if (width > kMaxSide || height > kMaxSide) return "image_too_large";
  const int side = min(width, height);
  config.options.use_cropping = 1;
  config.options.crop_left = (width - side) / 2;
  config.options.crop_top = (height - side) / 2;
  config.options.crop_width = side;
  config.options.crop_height = side;
  config.options.use_scaling = 1;
  config.options.scaled_width = kPanelSize;
  config.options.scaled_height = kPanelSize;
  config.output.colorspace = MODE_RGBA;
  config.output.is_external_memory = 1;
  config.output.u.RGBA.rgba = frameBuffer;
  config.output.u.RGBA.stride = kPanelSize * 4;
  config.output.u.RGBA.size = sizeof(frameBuffer);
  if (WebPDecode(data, size, &config) != VP8_STATUS_OK) return "decode_failed";
  mediaStop();
  panelShow(frameBuffer);
  return nullptr;
}

const char *mediaShowScaled(const uint8_t *data, size_t size) {
  const char *type = mediaType(data, size);
  if (!strcmp(type, "image/webp")) return showWebpScaled(data, size);
  if (!strcmp(type, "image/png")) return showPng(data, size);
  if (!strcmp(type, "image/jpeg")) return showJpeg(data, size);
  return "unsupported_format";
}
