#pragma once

#include <cstdint>
// pico
#include "pico/stdlib.h"
// framebuffer
#include "framebuffer/tft.h"


// ILI9342C: 320x240 (landscape-native) relative of the ILI9341. Used on
// Focus LCDs E26RE-RW300-N (2.6") and E23GA-CW320-N (2.3"). Register set and
// DCS commands are close to ILI9341's, but the panel is scanned the other way
// round, so unlike the ILI9341 drivers here, the unrotated (MV=0) state is
// landscape.
//
// To keep the Framebuffer convention (constructor takes the portrait shape),
// construct with width=240, height=320, same as Ws24 does.
//
// init() is the vendor's sample sequence (focus_lcd/sample.cpp). Only
// Rotation::landscape (MADCTL 0x08, what the vendor uses) is confirmed; the
// other three rotations use the standard MX/MY/MV combinations and have not
// been checked on hardware. See madctl().
class Ili9342c : public Tft
{

public:

    Ili9342c(TftIf &io, int rst_pin, int bk_pin, int width, int height,
             void *work = nullptr, int work_bytes = 0);

    void init() override;

private:

    virtual uint8_t madctl() const override;
};
