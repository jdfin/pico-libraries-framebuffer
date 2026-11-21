#pragma once

// E23GA-CW320-N, 8-bit 8080 parallel (BS1 low), write-only.
// D[7:0] must be eight consecutive GPIOs, D0 lowest.
// TODO: set these to match the E23 wiring (currently same as E26 test).
// Backlight: active high (1=on), PWM brightness on fb_led_gpio.

constexpr int fb_rdx_gpio = 1;
constexpr int fb_wrx_gpio = 2;
constexpr int fb_dcx_gpio = 3;
constexpr int fb_csx_gpio = 4;
constexpr int fb_rst_gpio = 5;
constexpr int fb_d0_gpio = 6; // D[n] is fb_d0_gpio + n
constexpr int fb_led_gpio = 15; // backlight, PWM
