// xteink-pokemon: host test of lib/UsbAudio (USB-C audio on the Metalio Plus): descriptor selection, packet sizes,
// PCM packing and the 16 kHz resampler.
#include <cmath>
#include <cstdio>
#include <vector>

#include "UacDescriptors.h"
#include "UacResampler.h"

static int failures = 0;
#define CHECK(expr)                                                \
  do {                                                             \
    if (!(expr)) {                                                 \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #expr); \
      ++failures;                                                  \
    }                                                              \
  } while (0)

using Bytes = std::vector<uint8_t>;

static void add(Bytes& b, std::initializer_list<int> v) {
  for (int x : v) b.push_back(static_cast<uint8_t>(x));
}

// A C-Media style UAC1 headset: AC 0, speaker AS 1 (alt 1: 2 ch 16-bit 48k/44.1k, adaptive), mic AS 2, HID 3.
static Bytes uac1Headset() {
  Bytes b;
  add(b, {9, 2, 0, 0, 4, 1, 0, 0x80, 50});              // configuration (length patched below)
  add(b, {9, 4, 0, 0, 0, 1, 1, 0, 0});                  // AC interface 0
  add(b, {10, 0x24, 1, 0x00, 0x01, 0x40, 0, 2, 1, 2});  // AC header 1.00
  add(b, {12, 0x24, 2, 1, 0x01, 0x01, 0, 2, 3, 0, 0, 0});  // input terminal 1 (USB streaming)
  add(b, {9, 0x24, 3, 3, 0x01, 0x03, 0, 1, 0});            // output terminal (headphones)
  add(b, {9, 4, 1, 0, 0, 1, 2, 0, 0});                     // AS 1 alt 0 (zero bandwidth)
  add(b, {9, 4, 1, 1, 1, 1, 2, 0, 0});                     // AS 1 alt 1
  add(b, {7, 0x24, 1, 1, 1, 0x01, 0x00});                  // AS general: terminal 1, PCM
  add(b, {14, 0x24, 2, 1, 2, 2, 16, 2, 0x80, 0xBB, 0x00, 0x44, 0xAC, 0x00});  // type I: 2 ch, 2 B, 48k, 44.1k
  add(b, {9, 5, 0x01, 0x09, 0xC0, 0x00, 1, 0, 0});         // ep 0x01 OUT iso adaptive, 192 B
  add(b, {7, 0x25, 1, 0x01, 0, 0, 0});                     // ep general: sampling frequency control
  add(b, {9, 4, 2, 0, 0, 1, 2, 0, 0});                     // AS 2 alt 0 (mic)
  add(b, {9, 4, 2, 1, 1, 1, 2, 0, 0});                     // AS 2 alt 1
  add(b, {7, 0x24, 1, 2, 1, 0x01, 0x00});
  add(b, {11, 0x24, 2, 1, 1, 2, 16, 1, 0x80, 0xBB, 0x00});
  add(b, {9, 5, 0x82, 0x05, 0x60, 0x00, 1, 0, 0});         // ep 0x82 IN: capture, never chosen
  add(b, {9, 4, 3, 0, 1, 3, 0, 0, 0});                     // HID
  add(b, {9, 0x21, 0x11, 1, 0, 1, 0x22, 0x3C, 0});
  add(b, {7, 5, 0x83, 3, 4, 0, 32});
  b[2] = static_cast<uint8_t>(b.size());
  b[3] = static_cast<uint8_t>(b.size() >> 8);
  return b;
}

// A UAC2 dongle: IAD, AC 0 (clock source 0x29, terminal 1 on it), AS 1: alt 1 32-bit, alt 2 16-bit, async + feedback.
static Bytes uac2Dongle() {
  Bytes b;
  add(b, {9, 2, 0, 0, 2, 1, 0, 0x80, 50});
  add(b, {8, 0x0B, 0, 2, 1, 0, 0x20, 0});                       // IAD
  add(b, {9, 4, 0, 0, 0, 1, 1, 0x20, 0});                       // AC, protocol 2.0
  add(b, {9, 0x24, 1, 0x00, 0x02, 8, 0x40, 0x00, 0});           // header 2.00
  add(b, {8, 0x24, 0x0A, 0x29, 0x03, 0x07, 0, 0});              // clock source 0x29
  add(b, {17, 0x24, 2, 1, 0x01, 0x01, 0, 0x29, 2, 3, 0, 0, 0, 0, 0, 0, 0});  // input terminal 1, clock 0x29
  add(b, {12, 0x24, 3, 3, 0x02, 0x03, 0, 1, 0x29, 0, 0, 0});    // output terminal
  add(b, {9, 4, 1, 0, 0, 1, 2, 0x20, 0});
  add(b, {9, 4, 1, 1, 2, 1, 2, 0x20, 0});                       // alt 1: 32-bit
  add(b, {16, 0x24, 1, 1, 0, 1, 0x01, 0, 0, 0, 2, 3, 0, 0, 0, 0});
  add(b, {6, 0x24, 2, 1, 4, 32});
  add(b, {7, 5, 0x01, 0x05, 0x40, 0x00, 1});                    // OUT iso async, 64 B, interval 1 (HS 125 us)
  add(b, {8, 0x25, 1, 0, 0, 0, 0, 0});
  add(b, {7, 5, 0x81, 0x11, 4, 0, 4});                          // feedback IN
  add(b, {9, 4, 1, 2, 2, 1, 2, 0x20, 0});                       // alt 2: 16-bit
  add(b, {16, 0x24, 1, 1, 0, 1, 0x01, 0, 0, 0, 2, 3, 0, 0, 0, 0});
  add(b, {6, 0x24, 2, 1, 2, 16});
  add(b, {7, 5, 0x01, 0x05, 0x20, 0x00, 1});
  add(b, {8, 0x25, 1, 0, 0, 0, 0, 0});
  add(b, {7, 5, 0x81, 0x11, 4, 0, 4});
  b[2] = static_cast<uint8_t>(b.size());
  b[3] = static_cast<uint8_t>(b.size() >> 8);
  return b;
}

static void descriptors() {
  const Bytes h = uac1Headset();
  const uac::Selection s = uac::selectPlayback(h.data(), h.size());
  CHECK(s.audioFunction && s.found);
  CHECK(s.candidates == 1);  // the mic's IN alternate is not playback
  CHECK(s.format.uacVersion == 1 && s.format.interfaceNumber == 1 && s.format.altSetting == 1);
  CHECK(s.format.endpoint == 0x01 && s.format.maxPacket == 192 && s.format.bInterval == 1);
  CHECK(s.format.channels == 2 && s.format.subslotBytes == 2 && s.format.bitResolution == 16);
  CHECK(s.format.rateCount == 2 && s.rate == 48000 && s.format.freqControl);
  CHECK(s.format.sync == uac::SyncType::Adaptive);
  CHECK(s.controlInterface == 0);

  const Bytes d = uac2Dongle();
  const uac::Selection t = uac::selectPlayback(d.data(), d.size());
  CHECK(t.found && t.candidates == 2);
  CHECK(t.format.uacVersion == 2 && t.format.altSetting == 2);  // 16-bit preferred over 32-bit
  CHECK(t.format.subslotBytes == 2 && t.format.channels == 2 && t.format.maxPacket == 32);
  CHECK(t.clockId == 0x29 && t.rate == 48000 && t.format.sync == uac::SyncType::Async);

  // A keyboard (no audio class) and a mic-only device: no playback.
  Bytes kb;
  add(kb, {9, 2, 25, 0, 1, 1, 0, 0x80, 50});
  add(kb, {9, 4, 0, 0, 1, 3, 1, 1, 0});
  add(kb, {7, 5, 0x81, 3, 8, 0, 10});
  const uac::Selection k = uac::selectPlayback(kb.data(), kb.size());
  CHECK(!k.audioFunction && !k.found);

  // Truncated or garbage input never reads past the end.
  CHECK(!uac::selectPlayback(h.data(), 20).found);
  const uint8_t junk[] = {0, 0, 0, 0};
  CHECK(!uac::selectPlayback(junk, sizeof(junk)).found);

  // Rates: continuous range, odd lists.
  uac::StreamFormat f;
  f.rateContinuous = true;
  f.rateCount = 2;
  f.rates[0] = 8000;
  f.rates[1] = 96000;
  CHECK(uac::pickRate(f) == 48000);
  f.rates[0] = 50000;
  CHECK(uac::pickRate(f) == 96000);
  uac::StreamFormat g;
  g.rateCount = 1;
  g.rates[0] = 22050;
  CHECK(uac::pickRate(g) == 22050);

  CHECK(uac::intervalUs(1, false) == 1000 && uac::intervalUs(1, true) == 125 && uac::intervalUs(4, true) == 1000);
}

static void packets() {
  uac::PacketClock c;
  c.configure(44100, 1000);
  uint32_t sum = 0, lo = 1000, hi = 0;
  for (int i = 0; i < 1000; ++i) {
    const uint32_t n = c.next();
    sum += n;
    lo = n < lo ? n : lo;
    hi = n > hi ? n : hi;
  }
  CHECK(sum == 44100 && lo == 44 && hi == 45 && c.maxFrames() == 45);
  c.configure(48000, 8000);  // high speed, every microframe
  sum = 0;
  for (int i = 0; i < 8000; ++i) sum += c.next();
  CHECK(sum == 48000);

  const int16_t st[] = {0x1234, -2, 100, 300};
  uint8_t out[32] = {};
  CHECK(uac::packFrames(st, 2, 2, 2, out) == 8);
  CHECK(out[0] == 0x34 && out[1] == 0x12 && out[2] == 0xFE && out[3] == 0xFF);
  CHECK(uac::packFrames(st, 1, 2, 3, out) == 6);
  CHECK(out[0] == 0 && out[1] == 0x34 && out[2] == 0x12 && out[3] == 0 && out[4] == 0xFE && out[5] == 0xFF);
  CHECK(uac::packFrames(st, 1, 2, 4, out) == 8);
  CHECK(out[0] == 0 && out[1] == 0 && out[2] == 0x34 && out[3] == 0x12 && out[7] == 0xFF);
  CHECK(uac::packFrames(st + 2, 1, 1, 2, out) == 2);  // mono device: the mean of 100 and 300
  CHECK(out[0] == 200 && out[1] == 0);
  CHECK(uac::packFrames(st, 1, 4, 2, out) == 8);  // channels past 2 silent
  CHECK(out[4] == 0 && out[5] == 0 && out[6] == 0 && out[7] == 0);
}

// Power at `freq` (Goertzel), normalised so a full-scale sine of amplitude A gives A^2/4-ish; compared relatively.
static double tonePower(const std::vector<int16_t>& x, size_t from, double freq, double rate) {
  const double w = 2 * 3.14159265358979323846 * freq / rate;
  double s1 = 0, s2 = 0;
  const double coeff = 2 * std::cos(w);
  for (size_t i = from; i < x.size(); ++i) {
    const double s0 = x[i] + coeff * s1 - s2;
    s2 = s1;
    s1 = s0;
  }
  const double n = static_cast<double>(x.size() - from);
  return (s1 * s1 + s2 * s2 - coeff * s1 * s2) / (n * n);
}

static std::vector<int16_t> run(uint32_t outRate, double freq, double amp, size_t inSamples) {
  uac::Resampler r;
  CHECK(r.configure(16000, outRate));
  std::vector<int16_t> in(inSamples);
  for (size_t i = 0; i < inSamples; ++i) in[i] = static_cast<int16_t>(std::lround(amp * std::sin(2 * 3.14159265358979 * freq * i / 16000.0)));
  std::vector<int16_t> out;
  int16_t buf[1024];
  for (size_t i = 0; i < inSamples; i += 160) {  // 10 ms chunks, as PlusAudio's blocks
    const size_t n = std::min<size_t>(160, inSamples - i);
    CHECK(r.maxOutput(n) <= 1024);
    const size_t got = r.process(&in[i], n, buf, 1024);
    out.insert(out.end(), buf, buf + got);
  }
  return out;
}

static void resampler() {
  // Sample counts follow the rate ratio.
  std::vector<int16_t> o48 = run(48000, 1000, 16000, 16000);
  CHECK(o48.size() == 48000);
  std::vector<int16_t> o44 = run(44100, 1000, 16000, 16000);
  CHECK(o44.size() >= 44099 && o44.size() <= 44101);

  // A 1 kHz tone keeps its level; almost nothing lands elsewhere.
  const std::vector<int16_t>* outs[] = {&o48, &o44};
  const double rates[] = {48000.0, 44100.0};
  for (int j = 0; j < 2; ++j) {
    const std::vector<int16_t>& o = *outs[j];
    const double rate = rates[j];
    const double p1k = tonePower(o, 200, 1000, rate);
    const double ref = 16000.0 * 16000.0 / 4;  // a sine of amplitude A: (A/2)^2
    CHECK(std::fabs(p1k / ref - 1.0) < 0.05);
    CHECK(tonePower(o, 200, 15000, rate) < ref * 1e-4);  // image of 1 kHz around 16 kHz: -40 dB
    CHECK(tonePower(o, 200, 17000, rate) < ref * 1e-4);
  }
  // 6 kHz passes; its image at 10 kHz is cut by 40 dB or more.
  std::vector<int16_t> o6 = run(48000, 6000, 16000, 16000);
  const double p6 = tonePower(o6, 200, 6000, 48000), p10 = tonePower(o6, 200, 10000, 48000);
  std::printf("6 kHz: %.3f of full level, image %.1f dB\n", p6 / (16000.0 * 16000.0 / 4), 10 * std::log10(p10 / p6));
  CHECK(p6 > 0.8 * 16000.0 * 16000.0 / 4);
  CHECK(p10 < p6 * 1e-4);

  // DC in, DC out; full scale does not wrap.
  uac::Resampler r;
  r.configure(16000, 48000);
  std::vector<int16_t> dc(400, 12345), out(1300);
  const size_t n = r.process(dc.data(), dc.size(), out.data(), out.size());
  CHECK(n == 1200);
  for (size_t i = 100; i < n; ++i) CHECK(std::abs(out[i] - 12345) <= 1);
  std::vector<int16_t> sq(400);
  for (size_t i = 0; i < sq.size(); ++i) sq[i] = (i / 8) % 2 ? 32767 : -32768;
  r.process(sq.data(), sq.size(), out.data(), out.size());  // clipped, not wrapped: no check beyond running
}

// The trim changes the output count by its ppm.
static void trim() {
  uac::Resampler r;
  r.configure(16000, 48000);
  std::vector<int16_t> in(16000, 1000), out(50000);
  r.setTrimPpm(5000);  // 0.5% fewer outputs
  size_t n = r.process(in.data(), in.size(), out.data(), out.size());
  CHECK(n >= 47760 - 2 && n <= 47760 + 2);
  r.configure(16000, 48000);
  r.setTrimPpm(-5000);
  n = r.process(in.data(), in.size(), out.data(), out.size());
  CHECK(n >= 48241 - 2 && n <= 48241 + 2);
  CHECK(r.maxOutput(16000) >= n);
  r.setTrimPpm(50000);
  CHECK(r.trimPpm() == uac::Resampler::kMaxTrimPpm);
}

// PlusUsbAudio's ring between PlusAudio's I2S-paced blocks (240 samples at 16 kHz, its clock off by `drift`) and a
// 48 kHz DAC taking 4 ms transfers, as in the firmware (prime 40 ms, cut back to 100 ms above 220 ms). With the servo:
// no underrun and no cut once started, for ten minutes, at +-0.45% (the owner's unit: within +-0.05%). With `stalls`
// the consumer misses 300 ms every 20 s (a panel refresh holding the CPU, as seen 2026-12-06): the ring overfills and
// is cut back once, and the servo does not take it for a drift.
static void drift(double drift, bool stalls = false) {
  constexpr uint32_t rate = 48000;
  uac::Resampler r;
  r.configure(16000, rate);
  uac::DriftServo servo;
  servo.configure(rate, 100);
  std::vector<int16_t> block(240, 0), out(1024);
  const double blockUs = 15000.0 / (1.0 + drift);
  double nextBlock = 0, nextTransfer = 0;
  size_t fill = 0;
  bool primed = false;
  int underruns = 0, drops = 0;
  double minMs = 1e9, maxMs = 0;
  const double endUs = 600e6;
  while (nextBlock < endUs || nextTransfer < endUs) {
    if (nextBlock <= nextTransfer) {
      const size_t got = r.process(block.data(), block.size(), out.data(), out.size());
      fill += got;
      r.setTrimPpm(servo.update(static_cast<uint32_t>(fill), 15));
      nextBlock += blockUs;
    } else {
      if (!primed && fill >= rate / 1000 * 40) primed = true;
      if (stalls && nextTransfer > 10e6 && static_cast<int64_t>(nextTransfer) % 20000000 == 0) {
        nextTransfer += 300000;  // nothing taken meanwhile
        continue;
      }
      if (primed) {
        size_t want = rate / 1000 * 4;
        if (fill > rate / 1000 * 220) {
          fill = rate / 1000 * 100;
          ++drops;
        }
        if (fill < want) {
          fill = 0;
          primed = false;
          ++underruns;
          servo.hold();
        } else {
          fill -= want;
        }
      }
      if (nextTransfer > 5e6) {
        minMs = std::min(minMs, fill * 1000.0 / rate);
        maxMs = std::max(maxMs, fill * 1000.0 / rate);
      }
      nextTransfer += 4000;
    }
  }
  std::printf("drift %+.2f%%%s: underruns %d, cuts %d, fill %.1f-%.1f ms, learnt %d ppm\n", drift * 100,
              stalls ? " with stalls" : "", underruns, drops, minMs, maxMs, servo.learntPpm());
  CHECK(underruns == 0);
  if (!stalls) {
    CHECK(drops == 0);
    CHECK(minMs > 30 && maxMs < 200);
  } else {
    CHECK(drops <= 600 / 20);  // at most one cut a stall
  }
  CHECK(std::abs(servo.learntPpm() - drift * 1e6) < 600);
}

int main() {
  descriptors();
  packets();
  resampler();
  trim();
  for (double d : {-0.0045, -0.0033, 0.0, 0.0033, 0.0045}) drift(d);
  for (double d : {-0.0005, 0.0, 0.0005}) drift(d, true);
  if (failures) {
    std::printf("%d check(s) failed\n", failures);
    return 1;
  }
  std::printf("usb audio host test: ok\n");
  return 0;
}
