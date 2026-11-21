#include <cassert>
#include <cstdint>
// pico
#include "pico/stdlib.h"
// framebuffer
#include "framebuffer/ili9342c_cmd.h"
#include "framebuffer/tft.h"
//
#include "framebuffer/ili9342c.h"

using namespace Ili9342cCmd;


Ili9342c::Ili9342c(TftIf &io, int rst_pin, int bk_pin, int width, int height,
                   void *work, int work_bytes) :
    Tft(io, rst_pin, bk_pin, width, height, work, work_bytes)
{
}


// Transcribed from the vendor's sample (focus_lcd/sample.cpp), in the same
// order. Not independently verified beyond checking parameter counts and
// meanings against the ILI9342C datasheet:
// * EXTC (c8h) = ff 93 42 is required to enable several of the registers
//   below (e.g. b4h, b6h, e0h, e1h).
// * b6h: the vendor's second parameter 0xe0 is REV=1 GS=1 SS=1, which flips
//   scan direction in both axes; that's why 0x08 is the "upright" MADCTL.
//   b6h has 4 parameters, the vendor only writes 2, leaving NL and PCDIV at
//   their defaults.
// * c0h (VRH1, VRH2) and c5h (VCOM) are tuning values from the vendor.
// The vendor's trailing CASET/RASET/RAMWR (full window) is omitted; every
// drawing operation sets its own window.
void Ili9342c::init()
{
    Tft::init();

    // reset: low pulse >= 10 us, then wait 120 ms before the next command
    hw_reset(10'000);
    sleep_ms(120);

    const uint16_t cmds[] = {
        // clang-format off
        wr_cmd | EXTC,      0xff, 0x93, 0x42,
        wr_cmd | MADCTL,    madctl(),
        wr_cmd | PIXSET,    0x55,           // 16 bits/pixel
        wr_cmd | PWCTRL1,   0x0c, 0x06,
        wr_cmd | PWCTRL2,   0x20,
        wr_cmd | VMCTRL1,   0xe7,
        wr_cmd | FRMCTR1,   0x00, 0x1b,
        wr_cmd | INVCTR,    0x02,
        wr_cmd | DISCTRL,   0x0a, 0xe0,
        wr_cmd | PGAMCTRL,  0x00, 0x04, 0x09, 0x05, 0x13, 0x09, 0x35, 0x69,
                            0x46, 0x04, 0x0c, 0x09, 0x15, 0x16, 0x0f,
        wr_cmd | NGAMCTRL,  0x00, 0x1f, 0x20, 0x03, 0x0f, 0x05, 0x38, 0x55,
                            0x4c, 0x04, 0x0e, 0x0b, 0x37, 0x37, 0x0f,
        wr_cmd | SLPOUT,
        wr_delay_ms | 120,
        wr_cmd | DISPON,
        // clang-format on
    };
    write_cmds(cmds, sizeof(cmds) / sizeof(cmds[0]));
}


// MADCTL for ILI9342C (see tft.h for the bit definitions).
//
// The panel's native scan (MADCTL MV=0) is landscape 320x240, so:
//   landscape   = vendor's value, confirmed (BGR only)
//   landscape2  = 180 degrees from that: MY|MX
//   portrait    = MV set, columns/rows swapped: MX|MV   (unverified)
//   portrait2   = MV set, the other way round: MY|MV    (unverified)
// The portrait pair is derived from the other two by analogy with the
// ILI9341 driver (Ws24), where landscape is 90 degrees clockwise from
// portrait; here portrait is 90 degrees counterclockwise from landscape.
// If a rotation comes out mirrored, swap the MX/MY bits for it.
uint8_t Ili9342c::madctl() const
{
    constexpr uint8_t BGR = 0x08;
    constexpr uint8_t MV = 0x20;
    constexpr uint8_t MX = 0x40;
    constexpr uint8_t MY = 0x80;

    switch (get_rotation()) {
    case Rotation::landscape:
        return BGR;
    case Rotation::portrait:
        return BGR | MX | MV;
    case Rotation::landscape2:
        return BGR | MX | MY;
    case Rotation::portrait2:
        return BGR | MY | MV;
    }
    assert(false);
    return BGR;
}
