#pragma once

#include <cstdint>


// Abstract panel I/O for Tft: everything Tft needs to talk to a controller
// chip over some serial link, independent of which link that actually is.
// TftSpi4If implements this over the Pico SDK's hardware SPI (4-wire, a
// separate D/C GPIO); TftSpi3If implements it over spi3.pio (3-wire, D/C
// sent in-band as a 9th bit per byte). Tft itself owns the DMA channel, its
// interrupt handler, and the async fill/copy queue (_ops[]) - none of that
// lives here. A TftIf implementation only ever needs to answer "write this
// byte/word now" or "here's where and how to DMA a burst of them."
class TftIf
{

public:

    virtual ~TftIf() = default;

    // Performs whatever hardware setup can't safely happen during static
    // construction (e.g. clock_get_hz(), spi_init()/spi3_init() - things
    // that need the runtime's own init to have already run). The
    // constructor itself only stores parameters, so it's safe to construct
    // a TftIf implementation as a static/global object; init() still must
    // run after that, and before any other TftIf method - Tft's own
    // constructor calls it, so this is automatic as long as the Tft (or
    // board) object itself isn't also static.
    virtual void init() = 0;

    // Actual achieved clock frequency. Requested vs. actual can differ -
    // both spi_init()'s baud divisor and a PIO clock divider have real
    // quantization.
    virtual int freq() const = 0;

    // Synchronous single-byte writes. D/C framing - however this transport
    // signals it (a GPIO for TftSpi4If, an in-band bit for TftSpi3If) - is
    // the implementation's problem, not the caller's.
    virtual void write_cmd(uint8_t byte) = 0;
    virtual void write_data(uint8_t byte) = 0;

    // Synchronous single 16-bit data value (D/C=data).
    virtual void write_data16(uint16_t value) = 0;

    // Synchronous (blocking, no DMA) bulk write of 'count' 16-bit data
    // values (D/C=data) from 'buf'. Used by print(), which re-fills and
    // re-flushes a small working buffer one chunk at a time and so must
    // block between chunks - see the comment on Tft::print().
    virtual void write_data16_blocking(const uint16_t *buf, int count) = 0;

    // Prepares for a burst of 16-bit data values (D/C=data) about to be
    // DMA'd via fifo_addr()/dreq() below. Must complete before the caller
    // starts that DMA transfer.
    virtual void begin_data16_burst() = 0;

    // Destination address and DREQ for DMA'ing 16-bit words, valid after
    // begin_data16_burst().
    virtual volatile void *fifo_addr() const = 0;
    virtual uint dreq() const = 0;

    // Waits for the transport to have genuinely finished everything
    // written/DMA'd so far - not just "DMA channel reports done": some
    // transports (spi3) still have to flush their own internal shift state
    // after the DMA channel itself is finished.
    virtual void wait_transport_idle() = 0;

    // Write command 'cmd', then read 'count' bytes back (D/C=data). Any dummy
    // byte the controller sends first is the first byte returned; the caller
    // knows its own command. Only for diagnostics, never while a DMA burst is
    // running. Returns false if this transport can't read (the default), in
    // which case 'buf' is untouched.
    virtual bool read_reg(uint8_t cmd, uint8_t *buf, int count)
    {
        (void)cmd;
        (void)buf;
        (void)count;
        return false;
    }

    // Number of times a wait inside this transport timed out and the
    // transport had to be forcibly resynchronized (see recover()). Waits
    // that can run in interrupt context must never block forever, so an
    // implementation bounds them and counts the failures here. Default: 0
    // (this transport doesn't bound its waits).
    virtual int errors() const
    {
        return 0;
    }

    // Abandon whatever the transport was doing and return it to a known idle
    // state: nothing queued, nothing shifting, chip select deasserted. Called
    // after a DMA transfer has been aborted. Default: nothing to do.
    virtual void recover()
    {
    }
};
