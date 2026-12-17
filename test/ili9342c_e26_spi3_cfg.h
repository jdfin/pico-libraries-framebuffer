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

#if defined(PICO_CALC_V1)

// pico-calc main board (boards/calc_v1.h): the module is soldered to a
// connector and strapped for 3-wire serial, so the pins come from the board
// header. The backlight (GPIO12) drives the CAT4104 EN/PWM input, which is
// dimmed with Tft's hardware PWM (5 kHz, 8 bit): the CAT4104 datasheet gives
// accurate linear dimming for 100 Hz-5 kHz down to 1% duty. GPIO12 is on PWM
// slice 6 (channel A), which the calculator's audio also uses (GPIO13), so
// this is fine for the display test but a real application has to decide who
// owns the slice (see boards/audio_backlight_pwm_vs_pio.md).
constexpr int fb_cs_gpio = PIN_DISP_CS;
constexpr int fb_scl_gpio = PIN_DISP_SCL;
constexpr int fb_sda_gpio = PIN_DISP_SDA;
constexpr int fb_rst_gpio = PIN_DISP_RES;
constexpr int fb_led_gpio = PIN_DISP_BL; // backlight, PWM

// The module is mounted upside down on the calculator board, so the tests'
// default orientation is flipped 180 degrees (see fb_tests.h).
#define FB_TESTS_INVERT 1

#else

constexpr int fb_cs_gpio = 0;
constexpr int fb_scl_gpio = 1;
constexpr int fb_sda_gpio = 2;
constexpr int fb_rst_gpio = 3;
constexpr int fb_led_gpio = 15; // backlight, PWM

#endif
