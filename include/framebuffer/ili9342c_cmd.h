#pragma once

#include <cstdint>

// ILI9342C command bytes (only the ones this project uses).
//
// Many match ILI9341's (ili9341_cmd.h), but the ILI9342C has its own
// extended-command set that must be unlocked with EXTC first, and its
// parameter lists differ in places (e.g. PWCTRL1 has VRH1 and VRH2), so this
// is a separate table rather than reusing Ili9341Cmd.

namespace Ili9342cCmd {

static constexpr uint8_t SLPOUT = 0x11;
static constexpr uint8_t DISPON = 0x29;
static constexpr uint8_t CASET = 0x2a;
static constexpr uint8_t RASET = 0x2b;
static constexpr uint8_t RAMWR = 0x2c;
static constexpr uint8_t MADCTL = 0x36;
static constexpr uint8_t PIXSET = 0x3a;
static constexpr uint8_t FRMCTR1 = 0xb1;
static constexpr uint8_t INVCTR = 0xb4;
static constexpr uint8_t DISCTRL = 0xb6;
static constexpr uint8_t PWCTRL1 = 0xc0;
static constexpr uint8_t PWCTRL2 = 0xc1;
static constexpr uint8_t VMCTRL1 = 0xc5;
static constexpr uint8_t EXTC = 0xc8; // FF 93 42 unlocks extended commands
static constexpr uint8_t PGAMCTRL = 0xe0;
static constexpr uint8_t NGAMCTRL = 0xe1;

}; // namespace Ili9342cCmd
