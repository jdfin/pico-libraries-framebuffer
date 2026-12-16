#pragma once

// E26RE-RW300-N, 3-wire 9-bit serial (spi3.pio / TftSpi3If), write-only.
//
// Module strapping (see docs/E26RE-RW300-N_Spec.pdf, "MCU Interface SET for
// IM Pins"): IM3=1, IM1=0, IM0=1 (the module ties IM2 high, so the
// controller sees IM[3:0] = 1101, "3-line 9-bit serial interface").
//
// Module pin    Function           Pico
//   8  SDA      serial data        fb_sda_gpio
//  15  RS(SCL)  serial clock       fb_scl_gpio
//  16  CS       chip select        fb_cs_gpio
//  17  RESET    reset (active low) fb_rst_gpio
// Unused inputs: WR(14), RD(13), VSYNC/HSYNC/DOTCLK/ENABLE (9-12) and
// DB17..DB0 should be tied to GND (or IOVCC for WR/RD), not left floating.
//
// Backlight: active high (1=on), PWM brightness on fb_led_gpio (same
// 2N3904 low-side switch as the parallel hookup).

constexpr int fb_cs_gpio = 0;
constexpr int fb_scl_gpio = 1;
constexpr int fb_sda_gpio = 2;
constexpr int fb_rst_gpio = 3;
constexpr int fb_led_gpio = 15; // backlight, PWM
