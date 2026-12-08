#pragma once

// xteink-pokemon: the Metalio Plus's Bluetooth audio chip (BH1098G) AT port, UART1 GPIO39 TX / 38 RX, 115200 (from
// inkdesk-metalio's metalio_bt_uart.cc). Shared by PlusAudio (mode 1: the board's speaker and microphone, the panel
// record) and PlusHeadset (mode 2: Bluetooth headphones). One exchange at a time: a Session holds the port's lock and
// installs the UART driver for its lifetime. Only on the Plus.

#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)

#include <cstddef>

namespace bt_uart {

class Session {
public:
    /** Waits up to `timeout_ms` for the port (another exchange may hold it). */
    explicit Session(int timeout_ms);
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    /** The lock is held and the driver is ready. */
    bool ok() const { return ok_; }

    /**
     * Sends a command line (with its CR LF); unread input is dropped first unless `keepInput` (a link that reports by
     * itself, mode 2, must not lose a reply). Lines off the chip's allowed list (MetalioPlusLogic.h) are refused.
     */
    bool Send(const char* line, bool keepInput = false);
    /**
     * Collects lines until one contains `prefix` (true) or ERROR / FAIL
     * (false, the line in `out` too), or `timeout_ms` passes.
     */
    bool WaitLine(const char* prefix, char* out, size_t size, int timeout_ms);
    /** The next line (printable ASCII, leading spaces dropped), waiting up to `timeout_ms`; false when none came. */
    bool ReadLine(char* out, size_t size, int timeout_ms);
    /**
     * Mode 1, local audio (amplifier + microphone to the ESP): AT+RX=2,
     * 700 ms, AT+MODE=1, "SET MODE 1" within 1 s; up to `attempts` tries,
     * 1 s apart. Waits first for the chip's 700 ms after power-up.
     */
    bool EnterMode1(int attempts);

private:
    bool locked_ = false;
    bool ok_ = false;
    char partial_[256] = {};
    size_t partialLen_ = 0;
};

/** The chip's mode as this firmware last set it: 0 unknown, 1 local audio, 2 Bluetooth headset. */
int CurrentMode();
void SetMode(int mode);
/** Mode 1 was confirmed since boot (the shared P14 rail never cycles in inkdesk). */
bool Mode1Confirmed();
/** Forget the confirmation (the chip stopped clocking I2S: it may have reset). */
void ForgetMode();

} // namespace bt_uart

#endif
