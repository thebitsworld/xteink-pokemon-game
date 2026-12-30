// decode <picture.jpg|png> <width> <height> <out prefix> [runs]: the reader's own decoder on the host, then other ways
// to four grays (_gray) and black and white (_mono) from the same decoded pixels. Writes PGM files; see compare.sh.
#include <BitmapHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <ImageToneMapper.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>

#include "DitherUtils.h"
#include "JpegToFramebufferConverter.h"
#include "PngToFramebufferConverter.h"

namespace {
using Pixels = std::vector<uint8_t>;

void writePgm(const std::string& path, int w, int h, const Pixels& pixels) {
  std::ofstream out(path, std::ios::binary);
  out << "P5\n" << w << " " << h << "\n255\n";
  out.write(reinterpret_cast<const char*>(pixels.data()), static_cast<std::streamsize>(pixels.size()));
}

// The box average of ImageToneMapper.
Pixels area(const Pixels& in, int sw, int sh, int w, int h) {
  if (sw < w || sh < h) return {};
  std::vector<uint32_t> sum(static_cast<size_t>(w) * h), count(sum.size());
  for (int y = 0; y < sh; ++y)
    for (int x = 0; x < sw; ++x) {
      const size_t i = static_cast<size_t>(y * h / sh) * w + x * w / sw;
      sum[i] += in[static_cast<size_t>(y) * sw + x];
      ++count[i];
    }
  Pixels out(sum.size());
  for (size_t i = 0; i < out.size(); ++i) out[i] = static_cast<uint8_t>(sum[i] / count[i]);
  return out;
}

// Mean brightness of today's four-gray matrix: black up to 29, white from 232. The black and white one is straight.
uint8_t stretch(int gray, bool mono) {
  return static_cast<uint8_t>(std::clamp(mono ? ((gray - 8) * 272) >> 8 : ((gray - 29) * 322) >> 8, 0, 255));
}

Pixels diffuse(const Pixels& in, int w, int h, bool mono, bool today, bool serpentine, int strength /* of 16 */) {
  const int step = mono ? 255 : 85;
  std::vector<int> now(w + 2), next(w + 2);
  Pixels out(in.size());
  for (int y = 0; y < h; ++y) {
    const bool back = serpentine && (y & 1);
    const int d = back ? -1 : 1;
    for (int i = 0; i < w; ++i) {
      const int x = back ? w - 1 - i : i;
      const int g = in[static_cast<size_t>(y) * w + x];
      const int v = std::clamp((today ? stretch(g, mono) : g) + now[x + 1], 0, 255);
      const int q = std::min((v + step / 2) / step, 255 / step);
      out[static_cast<size_t>(y) * w + x] = static_cast<uint8_t>(q * step);
      const int e = (v - q * step) * strength / 16;
      const int side = (e * 7) >> 4, behind = (e * 3) >> 4, down = (e * 5) >> 4;
      now[x + 1 + d] += side;
      next[x + 1 - d] += behind;
      next[x + 1] += down;
      next[x + 1 + d] += e - side - behind - down;
    }
    now.swap(next);
    std::fill(next.begin(), next.end(), 0);
  }
  return out;
}

Pixels matrix(const Pixels& in, int w, int h, bool mono) {
  Pixels out(in.size());
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const size_t i = static_cast<size_t>(y) * w + x;
      out[i] = (mono ? quantizeGrayToMono(in[i], x, y, true) : applyBayerDither4Level(in[i], x, y)) * 85;
    }
  return out;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 5) return 2;
  const std::string name = argv[1], prefix = argv[4];
  const int w = atoi(argv[2]), h = atoi(argv[3]), runs = argc > 5 ? atoi(argv[5]) : 0;
  std::ifstream in(name, std::ios::binary);
  const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), {});
  if (bytes.empty()) return 3;
  Storage.put(name, bytes);

  JpegToFramebufferConverter jpeg;
  PngToFramebufferConverter png;
  const bool isPng = name.size() > 4 && name.substr(name.size() - 4) == ".png";
  ImageToFramebufferDecoder& decoder = isPng ? static_cast<ImageToFramebufferDecoder&>(png) : jpeg;
  const auto decode = [&](int dw, int dh, bool mono, uint8_t* map) {
    GfxRenderer renderer(dw, dh);
    RenderConfig config;
    config.x = config.y = 0;
    config.maxWidth = dw;
    config.maxHeight = dh;
    config.useExactDimensions = true;
    config.useGrayscale = !mono;
    config.finalMonochrome = mono;
    config.cachePath = "out.pxc";
    config.grayMap = map;
    return decoder.decodeToFramebuffer(name, renderer, config);
  };

  if (runs) {
    for (const bool mono : {false, true}) {
      std::vector<double> times;
      for (int i = 0; i < runs; ++i) {
        const auto since = std::chrono::steady_clock::now();
        if (!decode(w, h, mono, nullptr)) return 4;
        times.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - since).count());
      }
      std::sort(times.begin(), times.end());
      printf("%s %s decode best %.3f median %.3f ms\n", name.c_str(), mono ? "mono" : "gray", times.front(), times[times.size() / 2]);
    }
    return 0;
  }

  // What the decoder itself puts on the page.
  Pixels nearest(static_cast<size_t>(w) * h);
  for (const bool mono : {false, true}) {
    if (!decode(w, h, mono, nearest.data()) || !decode(w, h, mono, nullptr)) return 4;
    const auto& cache = Storage.bytes("out.pxc");
    const size_t stride = (w + 3) / 4;
    if (cache.size() != 4 + stride * h) return 5;
    Pixels out(nearest.size());
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x) out[static_cast<size_t>(y) * w + x] = ((cache[4 + y * stride + x / 4] >> (6 - x % 4 * 2)) & 3) * 85;
    writePgm(prefix + "_reader_" + (mono ? "mono.pgm" : "gray.pgm"), w, h, out);
  }
  if (isPng) return 0;

  // The pixels JPEGDEC hands over, before the last scaling step.
  ImageDimensions size;
  if (!decoder.getDimensions(name, size)) return 6;
  const float scale = static_cast<float>(w) / size.width;
  const int d = scale <= 0.125f ? 8 : scale <= 0.25f ? 4 : scale <= 0.5f ? 2 : 1;
  const int sw = (size.width + d - 1) / d, sh = (size.height + d - 1) / d;
  Pixels full(static_cast<size_t>(sw) * sh);
  if (!decode(sw, sh, false, full.data())) return 7;
  Pixels mean = area(full, sw, sh, w, h);
  if (mean.empty()) mean = nearest;  // drawn larger: the decoder's bilinear pixels
  writePgm(prefix + "_source_gray.pgm", w, h, mean);
  for (const bool mono : {false, true}) {
    const auto put = [&](const char* variant, const Pixels& out) {
      writePgm(prefix + "_" + variant + (mono ? "_mono.pgm" : "_gray.pgm"), w, h, out);
    };
    put("bayer", matrix(nearest, w, h, mono));
    put("bayerarea", matrix(mean, w, h, mono));
    put("fsnear", diffuse(nearest, w, h, mono, true, false, 16));
    put("fs", diffuse(mean, w, h, mono, true, false, 16));
    put("serp", diffuse(mean, w, h, mono, true, true, 16));
    put("fs75", diffuse(mean, w, h, mono, true, false, 12));
    // Exactly what a scaled-down PNG gets.
    struct Sink { Pixels out; int step; } sink{Pixels(mean.size()), mono ? 255 : 85};
    freeink::ImageToneMapper mapper;
    if (!mapper.begin(w, h, w, h, mono ? 2 : 4, [](void* user, int y, const uint8_t* levels, int width) {
          auto* s = static_cast<Sink*>(user);
          for (int x = 0; x < width; ++x) s->out[static_cast<size_t>(y) * width + x] = static_cast<uint8_t>(levels[x] * s->step);
        }, &sink)) return 8;
    for (int y = 0; y < h; ++y) mapper.addSourceRow(&mean[static_cast<size_t>(y) * w]);
    mapper.finish();
    put("png", sink.out);
  }
}
