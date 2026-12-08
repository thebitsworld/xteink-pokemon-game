#pragma once

// xteink-pokemon: USB Audio Class (UAC1 and UAC2) playback for the Metalio E-INK4 Plus's USB-C port - the parts that
// need no hardware: which streaming interface of a configuration descriptor to use, how many frames go in each
// isochronous packet, and how PCM is laid out for the device. Written for this firmware from the USB Audio Class 1.0
// and 2.0 specifications; mzhBIT/MyPaperS31's docs/USB_AUDIO_OUTPUT_DESIGN.md (no licence: read, not copied) gave the
// plan. Host test: test/usb_audio.

#include <cstddef>
#include <cstdint>

namespace uac {

// --- Descriptor constants (USB 2.0 ch. 9, UAC 1.0 / 2.0 appendix A) ---
constexpr uint8_t DESC_INTERFACE = 0x04;
constexpr uint8_t DESC_ENDPOINT = 0x05;
constexpr uint8_t DESC_INTERFACE_ASSOC = 0x0B;
constexpr uint8_t DESC_CS_INTERFACE = 0x24;
constexpr uint8_t DESC_CS_ENDPOINT = 0x25;
constexpr uint8_t CLASS_AUDIO = 0x01;
constexpr uint8_t SUBCLASS_AUDIOCONTROL = 0x01;
constexpr uint8_t SUBCLASS_AUDIOSTREAMING = 0x02;
constexpr uint8_t PROTOCOL_UAC2 = 0x20;
constexpr uint8_t AC_INPUT_TERMINAL = 0x02;
constexpr uint8_t AC2_CLOCK_SOURCE = 0x0A;
constexpr uint8_t AC2_CLOCK_SELECTOR = 0x0B;
constexpr uint8_t AS_GENERAL = 0x01;
constexpr uint8_t AS_FORMAT_TYPE = 0x02;
constexpr uint8_t FORMAT_TYPE_I = 0x01;
constexpr uint8_t EP_GENERAL = 0x01;

enum class SyncType : uint8_t { None = 0, Async = 1, Adaptive = 2, Sync = 3 };

constexpr int kMaxRates = 8;

// One playback alternate setting: an isochronous OUT data endpoint carrying Type I PCM.
struct StreamFormat {
  uint8_t uacVersion = 1;     // 1 or 2
  uint8_t interfaceNumber = 0;
  uint8_t altSetting = 0;
  uint8_t endpoint = 0;       // OUT endpoint address
  uint16_t maxPacket = 0;     // bytes per service interval (all transactions)
  uint8_t bInterval = 1;
  SyncType sync = SyncType::None;
  uint8_t channels = 0;
  uint8_t subslotBytes = 0;   // 2, 3 or 4 bytes a sample
  uint8_t bitResolution = 0;
  uint8_t terminalLink = 0;   // the input terminal fed by this interface
  bool freqControl = false;   // UAC1: the endpoint takes SET_CUR sampling frequency
  // UAC1 only (UAC2 asks the clock entity): discrete rates, or [min, max] when rateContinuous.
  bool rateContinuous = false;
  uint8_t rateCount = 0;
  uint32_t rates[kMaxRates] = {};
};

struct Selection {
  bool audioFunction = false;  // any audio-class interface at all
  int candidates = 0;          // playback alternates seen
  bool found = false;
  StreamFormat format;
  uint32_t rate = 0;           // UAC1: the chosen rate; UAC2: the rate to try first (48 kHz)
  uint8_t controlInterface = 0;  // the AudioControl interface (UAC2 clock requests go there)
  uint8_t clockId = 0;           // UAC2: the clock source behind the terminal (0 = none found)
};

// The full-speed / high-speed service interval in microseconds of an isochronous endpoint.
constexpr uint32_t intervalUs(uint8_t bInterval, bool highSpeed) {
  return highSpeed ? (125u << (bInterval >= 1 && bInterval <= 16 ? bInterval - 1 : 0))
                   : 1000u * (bInterval ? bInterval : 1);
}

constexpr uint32_t readLe(const uint8_t* p, int n) {
  uint32_t v = 0;
  for (int i = n - 1; i >= 0; --i) v = (v << 8) | p[i];
  return v;
}

// Rates in preference order: what a USB DAC usually runs, the resampler doing the rest.
constexpr uint32_t kPreferredRates[] = {48000, 44100, 96000, 32000, 24000, 22050, 16000, 88200, 192000, 8000, 11025};

inline uint32_t pickRate(const StreamFormat& f) {
  if (f.uacVersion == 2) return 48000;
  if (f.rateContinuous && f.rateCount >= 2) {
    for (uint32_t r : kPreferredRates) {
      if (r >= f.rates[0] && r <= f.rates[1]) return r;
    }
    return f.rates[1] < 8000 ? 0 : f.rates[1];
  }
  for (uint32_t r : kPreferredRates) {
    for (int i = 0; i < f.rateCount; ++i) {
      if (f.rates[i] == r) return r;
    }
  }
  for (int i = 0; i < f.rateCount; ++i) {
    if (f.rates[i] >= 8000 && f.rates[i] <= 192000) return f.rates[i];
  }
  return 0;
}

// Higher is better: stereo, then mono; 16-bit, then 32, then 24; a usable rate.
inline int score(const StreamFormat& f) {
  if (f.channels == 0 || f.subslotBytes < 2 || f.subslotBytes > 4 || f.maxPacket == 0 || f.endpoint == 0) return -1;
  if (pickRate(f) == 0) return -1;
  int s = 0;
  s += f.channels == 2 ? 300 : f.channels == 1 ? 200 : 100;
  s += f.subslotBytes == 2 ? 30 : f.subslotBytes == 4 ? 20 : 10;
  s += f.sync == SyncType::Async ? 0 : 5;  // no feedback endpoint is read: adaptive / sync devices fit best
  return s;
}

// Walks a configuration descriptor (as usb_host_get_active_config_descriptor returns it, wTotalLength bytes).
inline Selection selectPlayback(const uint8_t* desc, size_t len) {
  Selection sel;
  struct Terminal {
    uint8_t id, clock;
  };
  Terminal terminals[16] = {};
  int terminalCount = 0;
  uint8_t firstClock = 0;
  struct Selector {
    uint8_t id, firstInput;
  };
  Selector selectors[4] = {};
  int selectorCount = 0;

  bool inAs = false, inAc = false;
  uint8_t lastControl = 0;  // the AudioControl interface the streaming interfaces that follow belong to
  uint8_t version = 1;
  StreamFormat cur;
  bool pcm = false, haveFormat = false, haveEp = false;
  int bestScore = -1;
  auto finish = [&] {
    if (inAs && cur.altSetting != 0 && haveEp) {
      ++sel.candidates;
      const int s = pcm && haveFormat ? score(cur) : -1;
      if (s > bestScore) {
        bestScore = s;
        sel.found = true;
        sel.format = cur;
        sel.rate = pickRate(cur);
        sel.controlInterface = lastControl;
      }
    }
    pcm = haveFormat = haveEp = false;
  };

  size_t pos = 0;
  while (pos + 2 <= len) {
    const uint8_t* d = desc + pos;
    const uint8_t dl = d[0];
    if (dl < 2 || pos + dl > len) break;
    const uint8_t type = d[1];
    if (type == DESC_INTERFACE && dl >= 9) {
      finish();
      inAs = d[5] == CLASS_AUDIO && d[6] == SUBCLASS_AUDIOSTREAMING;
      inAc = d[5] == CLASS_AUDIO && d[6] == SUBCLASS_AUDIOCONTROL;
      if (inAs || inAc) {
        sel.audioFunction = true;
        version = d[7] == PROTOCOL_UAC2 ? 2 : 1;
      }
      if (inAc) lastControl = d[2];
      cur = StreamFormat{};
      cur.uacVersion = version;
      cur.interfaceNumber = d[2];
      cur.altSetting = d[3];
    } else if (type == DESC_CS_INTERFACE && dl >= 3 && inAc) {
      const uint8_t sub = d[2];
      if (sub == AC_INPUT_TERMINAL && dl >= 4 && terminalCount < 16) {
        terminals[terminalCount++] = {d[3], static_cast<uint8_t>(version == 2 && dl >= 8 ? d[7] : 0)};
      } else if (version == 2 && sub == AC2_CLOCK_SOURCE && dl >= 4) {
        if (!firstClock) firstClock = d[3];
      } else if (version == 2 && sub == AC2_CLOCK_SELECTOR && dl >= 6 && selectorCount < 4) {
        selectors[selectorCount++] = {d[3], d[5]};
      }
    } else if (type == DESC_CS_INTERFACE && dl >= 3 && inAs) {
      const uint8_t sub = d[2];
      if (sub == AS_GENERAL) {
        if (version == 1 && dl >= 7) {
          cur.terminalLink = d[3];
          pcm = readLe(d + 5, 2) == 0x0001;  // wFormatTag PCM
        } else if (version == 2 && dl >= 11) {
          cur.terminalLink = d[3];
          pcm = d[5] == FORMAT_TYPE_I && (readLe(d + 6, 4) & 1u);  // bmFormats bit 0: PCM
          cur.channels = d[10];
        }
      } else if (sub == AS_FORMAT_TYPE && dl >= 4 && d[3] == FORMAT_TYPE_I) {
        if (version == 1 && dl >= 8) {
          cur.channels = d[4];
          cur.subslotBytes = d[5];
          cur.bitResolution = d[6];
          const uint8_t n = d[7];
          if (n == 0 && dl >= 14) {
            cur.rateContinuous = true;
            cur.rateCount = 2;
            cur.rates[0] = readLe(d + 8, 3);
            cur.rates[1] = readLe(d + 11, 3);
          } else {
            for (int i = 0; i < n && cur.rateCount < kMaxRates && 8 + 3 * (i + 1) <= dl; ++i) {
              cur.rates[cur.rateCount++] = readLe(d + 8 + 3 * i, 3);
            }
          }
          haveFormat = true;
        } else if (version == 2 && dl >= 6) {
          cur.subslotBytes = d[4];
          cur.bitResolution = d[5];
          haveFormat = true;
        }
      }
    } else if (type == DESC_ENDPOINT && dl >= 7 && inAs) {
      const uint8_t addr = d[2], attr = d[3];
      const bool iso = (attr & 0x03) == 0x01, out = (addr & 0x80) == 0, data = ((attr >> 4) & 0x03) == 0;
      if (iso && out && data && !haveEp) {
        const uint16_t w = static_cast<uint16_t>(readLe(d + 4, 2));
        cur.endpoint = addr;
        cur.maxPacket = static_cast<uint16_t>((w & 0x7FF) * (1 + ((w >> 11) & 0x03)));
        cur.bInterval = d[6];
        cur.sync = static_cast<SyncType>((attr >> 2) & 0x03);
        haveEp = true;
      }
    } else if (type == DESC_CS_ENDPOINT && dl >= 4 && inAs && haveEp && d[2] == EP_GENERAL) {
      cur.freqControl = version == 1 && (d[3] & 0x01);
    }
    pos += dl;
  }
  finish();
  if (!sel.found || bestScore < 0) {
    sel.found = false;
    return sel;
  }
  if (sel.format.uacVersion == 2) {
    for (int i = 0; i < terminalCount; ++i) {
      if (terminals[i].id == sel.format.terminalLink) sel.clockId = terminals[i].clock;
    }
    for (int i = 0; i < selectorCount; ++i) {
      if (selectors[i].id == sel.clockId) sel.clockId = selectors[i].firstInput;  // the selector's first source
    }
    if (!sel.clockId) sel.clockId = firstClock;
  }
  return sel;
}

// Frames per isochronous packet: `rate` frames a second spread over `intervalsPerSecond` packets, the remainder
// carried (44.1 kHz at 1 ms: nine packets of 44, one of 45).
class PacketClock {
 public:
  void configure(uint32_t rate, uint32_t intervalsPerSecond) {
    rate_ = rate;
    ips_ = intervalsPerSecond ? intervalsPerSecond : 1000;
    acc_ = 0;
  }
  uint32_t next() {
    acc_ += rate_;
    const uint32_t frames = acc_ / ips_;
    acc_ %= ips_;
    return frames;
  }
  uint32_t maxFrames() const { return (rate_ + ips_ - 1) / ips_; }

 private:
  uint32_t rate_ = 48000, ips_ = 1000, acc_ = 0;
};

// Interleaved 16-bit stereo frames to the device's layout: left/right on channels 0/1 (a mono device gets their
// mean, channels past 2 silence), each sample in `subslot` little-endian bytes, MSB-aligned. Returns bytes written.
inline size_t packFrames(const int16_t* stereo, size_t frames, uint8_t channels, uint8_t subslot, uint8_t* out) {
  uint8_t* p = out;
  for (size_t f = 0; f < frames; ++f) {
    const int32_t l = stereo[2 * f], r = stereo[2 * f + 1];
    for (uint8_t c = 0; c < channels; ++c) {
      const int32_t s = channels == 1 ? (l + r) / 2 : c == 0 ? l : c == 1 ? r : 0;
      const uint32_t v = static_cast<uint32_t>(s) << (8 * (subslot - 2));
      for (uint8_t b = 0; b < subslot; ++b) *p++ = static_cast<uint8_t>(v >> (8 * b));
    }
  }
  return static_cast<size_t>(p - out);
}

}  // namespace uac
