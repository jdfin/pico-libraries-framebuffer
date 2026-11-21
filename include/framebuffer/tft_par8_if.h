#pragma once

#include <cstdint>
// pico
#include "hardware/pio.h"
// framebuffer
#include "framebuffer/tft_if.h"


// TftIf implementation for an 8-bit 8080-style parallel bus (write-only: RDX
// is just held high). The bytes themselves and the WRX strobe come from a PIO
// state machine running par8.pio, which is what makes DMA of pixel data
// possible. D/CX and CSX are plain GPIOs set around each transfer, the same
// way TftSpi3If handles CS.
//
// Wiring: D[7:0] must be eight consecutive GPIOs with D0 the lowest. Every
// other signal can be any GPIO. All signals must be on the same PIO's
// GPIO range (i.e. don't straddle the pin 31/32 boundary on RP235x).
//
// WRX/CSX/D/CX/RDX polarity is the usual 8080 one: all active low, except
// D/CX which is 0=command, 1=data.
class TftPar8If : public TftIf
{

public:

    // byte_hz: requested byte (write cycle) rate; actual may differ, see
    // freq(). ILI9341/ILI9342C allow at most about 15 MHz (66 ns write
    // cycle); less is fine and easier on the wiring.
    // rd_pin: if >= 0, driven high and left there. Pass -1 if RDX is tied
    // high externally.
    TftPar8If(PIO pio, int d0_pin, int wr_pin, int rd_pin, int cs_pin,
              int dc_pin, float byte_hz);

    virtual void init() override;

    // Actual byte rate, valid after init().
    virtual int freq() const override
    {
        return _freq;
    }

    virtual void write_cmd(uint8_t byte) override;
    virtual void write_data(uint8_t byte) override;
    virtual void write_data16(uint16_t value) override;
    virtual void write_data16_blocking(const uint16_t *buf, int count) override;

    virtual void begin_data16_burst() override;

    virtual volatile void *fifo_addr() const override
    {
        return &_pio->txf[_sm];
    }

    virtual uint dreq() const override
    {
        return pio_get_dreq(_pio, _sm, true);
    }

    virtual void wait_transport_idle() override;

    // Needs RDX (rd_pin >= 0). Briefly takes D[7:0] and WRX away from the PIO
    // and bit-bangs the read, then gives them back; waits for the PIO to be
    // idle first and ends with it restarted, so don't call it from an
    // interrupt or while a DMA burst is in flight.
    virtual bool read_reg(uint8_t cmd, uint8_t *buf, int count) override;

    virtual int errors() const override
    {
        return _errors;
    }

    virtual void recover() override;

private:

    PIO _pio;
    int _d0_pin, _wr_pin, _rd_pin, _cs_pin, _dc_pin;
    float _byte_hz;

    uint _sm;
    uint _offset;
    pio_sm_config _sm_config;
    uint _bits; // 8 or 16: current autopull threshold
    int _freq;
    volatile int _errors; // waits that timed out (may be counted in an isr)

    // Longest we wait for the state machine to move on, anywhere. The most
    // it ever legitimately has to do is shift out the few words in its fifo
    // (microseconds at any sane byte rate), so this is very generous.
    static constexpr uint32_t io_timeout_us = 20'000;

    static constexpr bool cs_assert = false;
    static constexpr bool cs_deassert = true;

    static constexpr bool dc_command = false;
    static constexpr bool dc_data = true;

    bool wait_sm_idle();
    void put(uint32_t word);
    void timed_out();
    void set_bits(uint bits);
};
