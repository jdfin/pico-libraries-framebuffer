#pragma once

// Shared test/demo suite for every display driver's test executable
// (ws35_test.cpp, ws24_test.cpp, and the Newhaven/4D-Systems boards'
// equivalents). This is included, not compiled as its own translation
// unit: several tests (ImgButton, Nav, ...) build PixelImage<> glyph
// bitmaps at compile time sized from fb_width/fb_height, and other tests
// pick a board-appropriate Font, so this file needs those as genuine
// compile-time constants rather than runtime/link-time values. Each
// board's thin test .cpp defines them, then does:
//
//   #include "fb_tests.h"
//
// after which it can call fb_tests_run(fb) from main(). Every name in
// this file is 'static' (or inside an anonymous-linkage namespace), so
// each including .cpp gets its own independent copy - no ODR conflicts
// between the several executables that include this header.
//
// Board-specific names this file expects to already be declared:
//   fb_width, fb_height  - landscape logical size (int)
//   font                 - default text font (const Font &)
//   nav_font, id_font, toots_font, slider_font
//                        - per-namespace font picks scaled to this board
//                          (see the Nav/Id/Toots/Slider namespaces below)

#include <cassert>
#include <cstdio>
#include <cstring>
// pico
#include "pico/rand.h"
#include "pico/stdio.h"
#include "pico/stdlib.h"
// misc
#include "misc/argv.h"
#include "misc/str_ops.h"
#include "misc/util.h"
// framebuffer
#include "framebuffer/color.h"
#include "framebuffer/font.h"
#include "framebuffer/framebuffer.h"
#include "framebuffer/pixel_565.h"
#include "framebuffer/pixel_image.h"
#include "framebuffer/roboto.h"


// clang-format off
static void run_all(Framebuffer &fb);
static void rotations(Framebuffer &fb);
static void panel_status(Framebuffer &fb);
static void backlight_0(Framebuffer &fb);
static void backlight_25(Framebuffer &fb);
static void backlight_50(Framebuffer &fb);
static void backlight_75(Framebuffer &fb);
static void backlight_100(Framebuffer &fb);
static void corner_pixels(Framebuffer &fb);
static void corner_squares(Framebuffer &fb);
static void line_1(Framebuffer &fb);
static void hline_1(Framebuffer &fb);
static void colors_1(Framebuffer &fb);
static void colors_2(Framebuffer &fb);
static void colors_3(Framebuffer &fb);
static void draw_rect_1(Framebuffer &fb);
static void draw_rect_2(Framebuffer &fb);
static void fill_rect_1(Framebuffer &fb);
static void fill_rect_2(Framebuffer &fb);
static void fill_rect_3(Framebuffer &fb);
static void draw_circle_1(Framebuffer &fb);
static void draw_circle_2(Framebuffer &fb);
static void draw_circle_aa_1(Framebuffer &fb);
static void draw_circle_aa_2(Framebuffer &fb);
static void print_char_1(Framebuffer &fb);
static void print_string_1(Framebuffer &fb);
static void print_string_2(Framebuffer &fb);
static void print_string_3(Framebuffer &fb);
static void print_string_4(Framebuffer &fb);
namespace ImgChar { static void run(Framebuffer &fb); }
namespace ImgString { static void run(Framebuffer &fb); }
namespace ImgButton { static void run(Framebuffer &fb); }
namespace Label1 { static void run(Framebuffer &fb); }
namespace Font1 { static void run(Framebuffer &fb); };
namespace Screen { static void run(Framebuffer &fb); };
namespace ImgUpdate { static void run(Framebuffer &fb); }
namespace ImgDigits { static void run(Framebuffer &fb); }
// clang-format on

// Panel health, for controllers (ILI9341/ILI9342C, ST7789, ST7796) that answer
// DCS "Read Display Power Mode" (0Ah) and a transport that can read (so far
// only TftPar8If). The command returns a dummy byte, then a status byte:
//   D4 sleep out (0 = sleep in)    D3 normal mode on    D2 display on
// A healthy running panel has all three set. A panel that has gone white and
// ignores drawing is typically in sleep in, or display off, or has been reset.
static int panel_power_mode(Framebuffer &fb)
{
    uint8_t b[2] = {0, 0};
    if (!fb.read_reg(0x0a, b, 2))
        return -1; // can't read this panel
    return b[1];
}


static bool panel_ok(int pm)
{
    return pm < 0 || (pm & 0x1c) == 0x1c;
}


static void panel_report(Framebuffer &fb, const char *when)
{
    const int pm = panel_power_mode(fb);
    if (pm < 0) {
        printf("panel (%s): can't read it\n", when);
        return;
    }
    printf("panel (%s): power mode 0x%02x: sleep %s, display %s%s\n", when, pm,
           (pm & 0x10) ? "out" : "IN", (pm & 0x04) ? "on" : "OFF",
           panel_ok(pm) ? "" : "   *** NOT HEALTHY");
}


// Diagnostics for a panel that sometimes goes white and ignores everything
// until re-initialized. None of these are part of run_all. Each fills the
// screen over and over, until a key is pressed, with one solid color whose two
// pixel bytes are chosen on purpose, to find out whether the bytes themselves
// can upset the panel.
// (If D/CX ever reads "command" while a pixel byte is on the bus, the
// controller executes that byte as a command: 0x01 is software reset, 0x10
// is sleep in, 0x28 is display off - any of which leaves the screen white.)
// The bp_ones and bp_toggle tests are controls with harmless bytes: if the
// screen dies on one of those, it isn't about the byte values. Run each test
// by itself, resetting the board in between; the screen ends up showing the
// pattern's color unless the panel died.
static bool stop_requested(); // defined below

static void byte_pattern(Framebuffer &fb, uint16_t word, const char *what)
{
    printf("pattern 0x%04x: %s\n", word, what);
    printf("(press any key to stop)\n");
    // inverse of Pixel565's conversion: these give back exactly 'word'
    const Color c(uint8_t((word >> 11) << 3),
                  uint8_t(((word >> 5) & 0x3f) << 2),
                  uint8_t((word & 0x1f) << 3));
    int fills = 0;
    do {
        fb.fill_rect(0, 0, fb.width(), fb.height(), c);
        fills++;
    } while (!stop_requested());
    //panel_report(fb, "right after the key press");
    fb.wait_idle();
    printf("done, %d full-screen fills\n", fills);
    //panel_report(fb, "queued fills drained");
    // Keep the bus idle for a few seconds. (The panel_report() calls that used
    // to be in this loop are commented out on purpose: reading the panel is a
    // command cycle after the last burst, which might itself be what keeps the
    // panel from dying. Re-enable them to see its state again.)
    for (int sec = 1; sec <= 5; sec++) {
        sleep_ms(1000);
        //char when[24];
        //snprintf(when, sizeof(when), "+%d s", sec);
        //panel_report(fb, when);
    }
}

static void bp_ones(Framebuffer &fb)
{
    byte_pattern(fb, 0xffff, "control: all ones, nothing toggles");
}

static void bp_toggle(Framebuffer &fb)
{
    byte_pattern(fb, 0x55aa, "control: bytes 0x55,0xaa so every data line toggles");
}

static void bp_harmless(Framebuffer &fb)
{
    byte_pattern(fb, 0x1111, "bytes 0x11 (sleep out: harmless if executed)");
}

static void bp_swreset(Framebuffer &fb)
{
    byte_pattern(fb, 0x0101, "bytes 0x01 (software reset if executed)");
}

static void bp_sleepin(Framebuffer &fb)
{
    byte_pattern(fb, 0x1010, "bytes 0x10 (sleep in if executed)");
}

static void bp_dispoff(Framebuffer &fb)
{
    byte_pattern(fb, 0x2828, "bytes 0x28 (display off if executed)");
}

static void bp_fill3_a(Framebuffer &fb)
{
    byte_pattern(fb, 0x1082, "word from fill_rect_3: 0x10 (sleep in) then 0x82");
}

static void bp_fill3_b(Framebuffer &fb)
{
    byte_pattern(fb, 0x4228, "word from fill_rect_3: 0x42 then 0x28 (display off)");
}

static struct {
    const char *name;
    void (*func)(Framebuffer &);
    // true: don't reset rotation and clear the screen before running this
    // test (for tests that only change a setting, e.g. the backlight, and
    // so should leave whatever is on the screen alone).
    bool keep_screen = false;
    // true: run_all() skips this test (it changes a setting that should stay
    // put, e.g. the backlight, or it is run_all itself).
    bool skip_all = false;
} tests[] = {
    {"rotations", rotations},
    {"backlight_0", backlight_0, true, true},
    {"backlight_25", backlight_25, true, true},
    {"backlight_50", backlight_50, true, true},
    {"backlight_75", backlight_75, true, true},
    {"backlight_100", backlight_100, true, true},
    {"corner_pixels", corner_pixels},
    {"corner_squares", corner_squares},
    {"line_1", line_1},
    {"hline_1", hline_1},
    {"colors_1", colors_1},
    {"colors_2", colors_2},
    {"colors_3", colors_3},
    {"draw_rect_1", draw_rect_1},
    {"draw_rect_2", draw_rect_2},
    {"fill_rect_1", fill_rect_1},
    {"fill_rect_2", fill_rect_2},
    {"fill_rect_3", fill_rect_3},
    {"draw_circle_1", draw_circle_1},
    {"draw_circle_2", draw_circle_2},
    {"draw_circle_aa_1", draw_circle_aa_1},
    {"draw_circle_aa_2", draw_circle_aa_2},
    {"print_char_1", print_char_1},
    {"print_string_1", print_string_1},
    {"print_string_2", print_string_2},
    {"print_string_3", print_string_3},
    {"print_string_4", print_string_4},
    {"ImgChar", ImgChar::run},
    {"ImgString", ImgString::run},
    {"ImgButton", ImgButton::run},
    {"Label1", Label1::run},
    {"Font1", Font1::run},
    {"Screen", Screen::run},
    {"ImgUpdate", ImgUpdate::run},
    {"ImgDigits", ImgDigits::run},
    {"run_all", run_all, false, true},
    {"panel_status", panel_status, true, true},
    {"bp_ones", bp_ones, false, true},
    {"bp_toggle", bp_toggle, false, true},
    {"bp_harmless", bp_harmless, false, true},
    {"bp_swreset", bp_swreset, false, true},
    {"bp_sleepin", bp_sleepin, false, true},
    {"bp_dispoff", bp_dispoff, false, true},
    {"bp_fill3_a", bp_fill3_a, false, true},
    {"bp_fill3_b", bp_fill3_b, false, true},
};
static const int num_tests = sizeof(tests) / sizeof(tests[0]);


// Test menu is printed in this many columns, filled top-to-bottom then
// left-to-right (so test numbers increase going down a column, then
// continue at the top of the next one). Every column holds the same
// number of entries except the last, which holds however many are left
// over.
static constexpr int help_cols = 4;

static void help()
{
    printf("\n");
    printf("Usage: enter test number (0..%d)\n", num_tests - 1);

    const int rows = (num_tests + help_cols - 1) / help_cols;

    int name_wid = 0;
    for (int i = 0; i < num_tests; i++) {
        int len = (int)strlen(tests[i].name);
        if (len > name_wid)
            name_wid = len;
    }

    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < help_cols; c++) {
            int i = c * rows + r;
            if (i < num_tests)
                printf("%2d: %-*s  ", i, name_wid, tests[i].name);
        }
        printf("\n");
    }
    printf("\n");
}


// Set FB_TESTS_INVERT to 1 (in the board's cfg header, before this file is
// included) when the panel is mounted upside down: the tests' default
// landscape/portrait orientations then use their 180-degree counterparts.
#ifndef FB_TESTS_INVERT
#define FB_TESTS_INVERT 0
#endif

// Rotation to use for the test's logical "landscape" (or "portrait").
static Framebuffer::Rotation test_rotation(Framebuffer::Rotation r)
{
#if FB_TESTS_INVERT
    switch (r) {
        case Framebuffer::Rotation::portrait:
            return Framebuffer::Rotation::portrait2;
        case Framebuffer::Rotation::landscape:
            return Framebuffer::Rotation::landscape2;
        case Framebuffer::Rotation::portrait2:
            return Framebuffer::Rotation::portrait;
        case Framebuffer::Rotation::landscape2:
            return Framebuffer::Rotation::landscape;
    }
#endif
    return r;
}


static void reinit_screen(Framebuffer &fb)
{
    // landscape, connector to the left (or the opposite if inverted)
    fb.set_rotation(test_rotation(Framebuffer::Rotation::landscape));

    // fill with black
    fb.fill_rect(0, 0, fb.width(), fb.height(), Color::black());
}


// The driver recovers on its own if a DMA or transport wait stops making
// progress (see Tft::wait_progress()), instead of hanging. That should never
// happen; if it does, say so, since the screen is probably wrong.
static void report_errors(Framebuffer &fb)
{
    static int reported = 0;
    fb.wait_idle(); // anything stuck in flight shows up (as an error) here
    const int errs = fb.errors();
    if (errs != reported) {
        printf("*** WARNING: %d driver recoveries (DMA/transport stalled), "
               "%d new\n",
               errs, errs - reported);
        reported = errs;
    }

    // Disabled on purpose, same reason as in byte_pattern(): this read is a
    // command cycle after every test's last burst. Re-enable to have every
    // test check the panel's power mode.
    //const int pm = panel_power_mode(fb);
    //if (!panel_ok(pm))
    //    printf("*** WARNING: panel is not healthy: power mode 0x%02x "
    //           "(sleep %s, display %s)\n",
    //           pm, (pm & 0x10) ? "out" : "IN", (pm & 0x04) ? "on" : "OFF");
}


// run_all() support
//
// Outside run_all(), a test that runs "until a key is pressed" just polls for
// a key, and sleeps are plain sleeps. While run_all() is cycling:
// * those tests also stop after all_test_ms, so the cycle moves on;
// * a key press (seen by stop_requested() or test_sleep_ms()) means "stop
//   everything", not just "stop this test": it sets all_abort, after which
//   test_sleep_ms() returns immediately so the current test finishes quickly
//   and run_all() returns to the menu.
static constexpr uint32_t all_test_ms = 10'000; // for tests that never end
static constexpr uint32_t all_delay_ms = 2'000; // pause between tests

static bool all_mode = false;
static bool all_abort = false;
static absolute_time_t all_test_end;

static bool key_pressed()
{
    int c = stdio_getchar_timeout_us(0);
    return 0 <= c && c <= 255;
}


// For tests that would otherwise run until a key is pressed: poll this
// between iterations and stop when it returns true.
static bool stop_requested()
{
    if (!all_mode)
        return key_pressed();
    if (all_abort)
        return true;
    if (key_pressed()) {
        all_abort = true;
        return true;
    }
    return time_reached(all_test_end);
}


// sleep_ms() for the tests' deliberate pauses, which in run_all() mode should
// cut short on a key press.
static void test_sleep_ms(uint32_t ms)
{
    if (!all_mode) {
        sleep_ms(ms);
        return;
    }
    const absolute_time_t end = make_timeout_time_ms(ms);
    while (!all_abort && !time_reached(end)) {
        if (key_pressed())
            all_abort = true;
        else
            sleep_ms(1);
    }
}


// Cycle through every test forever (or until a key is pressed), pausing
// all_delay_ms between tests.
static void run_all(Framebuffer &fb)
{
    printf("(press any key to stop)\n");

    all_mode = true;
    all_abort = false;

    for (int pass = 1; !all_abort; pass++) {
        printf("--- pass %d ---\n", pass);
        for (int i = 0; i < num_tests && !all_abort; i++) {
            if (tests[i].skip_all)
                continue;
            printf("Running \"%s\"\n", tests[i].name);
            if (!tests[i].keep_screen)
                reinit_screen(fb);
            all_test_end = make_timeout_time_ms(all_test_ms);
            tests[i].func(fb);
            report_errors(fb);
            test_sleep_ms(all_delay_ms);
        }
    }

    all_mode = false;
    printf("\n");
}


// Entry point called from each board's main() once the display is
// initialized, rotated, and backlit: prints the test menu and dispatches
// entered test numbers until reset.
//
// start_run_all: go straight into run_all() before showing the menu (e.g.
// when running stand-alone with no serial terminal). A key press stops it
// and drops to the menu as usual.
static void fb_tests_run(Framebuffer &fb, bool start_run_all = false)
{
    Argv argv(1); // verbosity == 1 means echo

    // Default backlight for the test session; "backlight_NN" tests change
    // it from here, and it sticks at whatever was last set.
    fb.brightness(50);

    if (start_run_all)
        run_all(fb);

    help();
    printf("> ");

    while (true) {
        int c = stdio_getchar_timeout_us(0);
        if (0 <= c && c <= 255) {
            if (argv.add_char(char(c))) {
                int test_num = -1;
                printf("\n");
                if (argv.argc() != 1) {
                    printf("One integer only (got %d)\n", argv.argc());
                    help();
                } else if (!str_to_int(argv[0], &test_num)) {
                    printf("Invalid test number: \"%s\"\n", argv[0]);
                    help();
                } else if (test_num < 0 || test_num >= num_tests) {
                    printf("Test number out of range: %d\n", test_num);
                    help();
                } else {
                    printf("Running \"%s\"\n", tests[test_num].name);
                    printf("\n");
                    if (!tests[test_num].keep_screen)
                        reinit_screen(fb);
                    tests[test_num].func(fb);
                    report_errors(fb);
                }
                printf("> ");
                argv.reset();
            }
        }
    }
}


static void mark_origin(Framebuffer &fb, const char *label, const Color c)
{
    fb.line(0, 0, fb.width() / 2 - 1, 0, c);
    fb.line(0, 1, 0, fb.height() / 2 - 1, c);
    fb.print(1, 1, label, font, c, Color::black());
    char str[32];
    sprintf(str, "%dw x %dh", fb.width(), fb.height());
    fb.print(1, 1 + font.height(), str, font, c, Color::black());
}


static void rotations(Framebuffer &fb)
{
    const uint32_t delay_ms = 2000;

    fb.fill_rect(0, 0, fb.width(), fb.height(), Color::black());
    sleep_ms(100);

    fb.set_rotation(Framebuffer::Rotation::portrait);
    mark_origin(fb, "portrait (red)", Color::red());
    test_sleep_ms(delay_ms);

    fb.set_rotation(Framebuffer::Rotation::landscape);
    mark_origin(fb, "landscape (lime)", Color::lime());
    test_sleep_ms(delay_ms);

    fb.set_rotation(Framebuffer::Rotation::portrait2);
    mark_origin(fb, "portrait2 (lt blue)", Color::light_blue());
    test_sleep_ms(delay_ms);

    fb.set_rotation(Framebuffer::Rotation::landscape2);
    mark_origin(fb, "landscape2 (white)", Color::white());
    test_sleep_ms(delay_ms);
}


// Reads the controller's power mode and ID registers, without touching the
// screen. If the ID bytes look plausible, reading works and the power mode
// can be believed. (ILI9342C: RDDID 04h gives a dummy and 3 bytes; ID4 D3h
// gives a dummy then 00 93 42.)
static void panel_status(Framebuffer &fb)
{
    panel_report(fb, "now");
    uint8_t id[4] = {0, 0, 0, 0};
    if (fb.read_reg(0x04, id, 4))
        printf("RDDID  (04h): dummy 0x%02x, 0x%02x 0x%02x 0x%02x\n", id[0],
               id[1], id[2], id[3]);
    if (fb.read_reg(0xd3, id, 4))
        printf("ID4    (D3h): dummy 0x%02x, 0x%02x 0x%02x 0x%02x\n", id[0],
               id[1], id[2], id[3]);
}


static void backlight_0(Framebuffer &fb)
{
    printf("Backlight: 0%%\n");
    fb.brightness(0);
}


static void backlight_25(Framebuffer &fb)
{
    printf("Backlight: 25%%\n");
    fb.brightness(25);
}


static void backlight_50(Framebuffer &fb)
{
    printf("Backlight: 50%%\n");
    fb.brightness(50);
}


static void backlight_75(Framebuffer &fb)
{
    printf("Backlight: 75%%\n");
    fb.brightness(75);
}


static void backlight_100(Framebuffer &fb)
{
    printf("Backlight: 100%%\n");
    fb.brightness(100);
}


static void corner_pixels(Framebuffer &fb)
{
    const Color c = Color::white();
    fb.pixel(0, 0, c);
    fb.pixel(0, fb.height() - 1, c);
    fb.pixel(fb.width() - 1, 0, c);
    fb.pixel(fb.width() - 1, fb.height() - 1, c);
}


static void corner_squares(Framebuffer &fb)
{
    const int size = 10;
    for (int i = 0; i < size; i++) {
        for (int j = 0; j < size; j++) {
            fb.pixel(i, j, Color::red());
            fb.pixel(i, fb.height() - 1 - j, Color::lime());
            fb.pixel(fb.width() - 1 - i, j, Color::blue());
            fb.pixel(fb.width() - 1 - i, fb.height() - 1 - j, Color::white());
        }
    }
}


static void line_1(Framebuffer &fb)
{
    const Color c = Color::white();
    int w1 = fb.width() - 1;
    int h1 = fb.height() - 1;
    fb.line(100, 100, 0, 0, c);
    fb.line(100, 100, 0, h1, c);
    fb.line(100, 100, w1, 0, c);
    fb.line(100, 100, w1, h1, c);
}


static void hline_1(Framebuffer &fb)
{
    // should be able to see that each successive line drawn is one pixel shorter
    const Color c = Color::white();
    fb.line(0, 0, fb.width() - 1, 0, c);
    fb.line(0, 2, fb.width() - 2, 2, c);
    fb.line(0, 4, fb.width() - 3, 4, c);
    fb.line(0, 6, fb.width() - 4, 6, c);
    fb.line(0, 8, fb.width() - 5, 8, c);
}


// This shows brightness gradations for primary and secondary colors.
static void colors_1(Framebuffer &fb)
{
    // red and blue have 32 brightness levels (5 bits)
    // green has 64 (6 bits)
    // landscape, divide vertically into 64 brightness levels
    const int levels = 64;

    // red, yellow, green, cyan, blue, magenta, red
    const int wid_band = fb.width() / 7;

    // center it all by starting right of zero a few pixels
    const int hor_red = (fb.width() - wid_band * 7) / 2;
    const int hor_yel = hor_red + wid_band;
    const int hor_grn = hor_yel + wid_band;
    const int hor_cyn = hor_grn + wid_band;
    const int hor_blu = hor_cyn + wid_band;
    const int hor_mgt = hor_blu + wid_band;
    const int hor_rd2 = hor_mgt + wid_band;

    for (int row = 0; row < fb.height(); row++) {
        int level = row * levels / fb.height();
        int brt = level * 4;
        assert(0 <= brt && brt <= 255);
        int brt_pct = brt * 100 / 255;
        assert(0 <= brt_pct && brt_pct <= 100);
        fb.fill_rect(hor_red, row, wid_band, 1, Color::red(brt_pct));
        fb.fill_rect(hor_yel, row, wid_band, 1, Color::yellow(brt_pct));
        fb.fill_rect(hor_grn, row, wid_band, 1, Color::green(brt_pct));
        fb.fill_rect(hor_cyn, row, wid_band, 1, Color::cyan(brt_pct));
        fb.fill_rect(hor_blu, row, wid_band, 1, Color::blue(brt_pct));
        fb.fill_rect(hor_mgt, row, wid_band, 1, Color::magenta(brt_pct));
        fb.fill_rect(hor_rd2, row, wid_band, 1, Color::red(brt_pct));
    }
}


// HSB (Hue, Saturation, Brightness) color test.
//
// This demonstrates the Color::hsb() function by creating a color chart:
// - Horizontal axis: Hue sweep from 0° to 360° (full color wheel)
// - Vertical axis: Top half shows saturation levels (100% brightness)
//                  Bottom half shows brightness levels (100% saturation)
//
static void colors_3(Framebuffer &fb)
{
    // row=0 -> sat=0, brt=100
    // row=height/2 -> sat=100, brt=100
    for (int row = 0; row < fb.height() / 2; row++) {
        int sat = row * 100 / (fb.height() / 2);
        for (int col = 0; col < fb.width(); col++) {
            int hue = col * 360 / fb.width();
            fb.pixel(col, row, Color::hsb(hue, sat, 100));
        }
    }

    // row=height/2 -> sat=100, brt=100
    // row=height -> sat=100, brt=0
    for (int row = fb.height() / 2; row < fb.height(); row++) {
        int brt = 100 - (row - fb.height() / 2) * 100 / (fb.height() / 2);
        for (int col = 0; col < fb.width(); col++) {
            int hue = col * 360 / fb.width();
            fb.pixel(col, row, Color::hsb(hue, 100, brt));
        }
    }

    // draw a grid
    const int grid_rows = 8; // 25% per row
    const int grid_row_spc = fb.height() / grid_rows;
    for (int row = grid_row_spc; row < fb.height(); row += grid_row_spc)
        fb.line(0, row, fb.width() - 1, row, Color::gray());
    // 60 degrees per column doesn't divide evenly into common screen widths
    const int grid_cols = 6; // 60 degrees per column
    for (int col = 1; col < grid_cols; col++) {
        int c = col * fb.width() / grid_cols;
        fb.line(c, 0, c, fb.height() - 1, Color::gray());
    }
}


// Similar to colors_1, but instead of distinct vertical bands for each color,
// we blend smoothly from one to the next horizontally.
//
// We still have the pure primary and secondary colors, but blend from one
// to the next. For example, red (255,0,0) blends to yellow (255,255,0) by
// increasing green as we move across. Then yellow blends to green (0,255,0)
// by decreasing red, and so on.
//
// There are six blends:
//   red (255,0,0)
//   red to yellow (increasing green)
//   yellow (255,255,0)
//   yellow to green (decreasing red)
//   green (0,255,0)
//   green to cyan (increasing blue)
//   cyan (0,255,255)
//   cyan to blue (decreasing green)
//   blue (0,0,255)
//   blue to magenta (increasing red)
//   magenta (255,0,255)
//   magenta to red (decreasing blue)
//   red (255,0,0)
static void colors_2(Framebuffer &fb)
{
    const int ver_levels = 64;
    const int hgt_box = fb.height() / ver_levels;
    // horizontal levels: 6 blends * 64 levels each = 384, so 1 pixel per level
    //   red                          yellow                          green
    // 252,0,0 252,4,0 ... 252,248,0 252,252,0 248,252,0 ... 4,252,0 0,252,0
    const int hor_levels = 64;
    const int wid_box = 1;
    // start offset to center it all
    const int hor_0 = (fb.width() - 6 * hor_levels) / 2;

    for (int row = 0; row < ver_levels; row++) {
        int brt = row * 4; // 0..252
        int ver = row * hgt_box;
        int hor = hor_0;
        // red to yellow (increasing green)
        for (int lvl = 0; lvl <= 252; lvl += 4, hor++)
            fb.fill_rect(hor, ver, wid_box, hgt_box, Color(252, lvl, brt));
        // yellow to green (decreasing red)
        for (int lvl = 252; lvl >= 0; lvl -= 4, hor++)
            fb.fill_rect(hor, ver, wid_box, hgt_box, Color(lvl, 252, brt));
        // green to cyan (increasing blue)
        for (int lvl = 0; lvl <= 252; lvl += 4, hor++)
            fb.fill_rect(hor, ver, wid_box, hgt_box, Color(brt, 252, lvl));
        // cyan to blue (decreasing green)
        for (int lvl = 252; lvl >= 0; lvl -= 4, hor++)
            fb.fill_rect(hor, ver, wid_box, hgt_box, Color(brt, lvl, 252));
        // blue to magenta (increasing red)
        for (int lvl = 0; lvl <= 252; lvl += 4, hor++)
            fb.fill_rect(hor, ver, wid_box, hgt_box, Color(lvl, brt, 252));
        // magenta to red (decreasing blue)
        for (int lvl = 252; lvl >= 0; lvl -= 4, hor++)
            fb.fill_rect(hor, ver, wid_box, hgt_box, Color(252, brt, lvl));
    }
}


static void draw_rect_1(Framebuffer &fb)
{
    fb.draw_rect(0, 0, fb.width(), fb.height(), Color::white());
}


static void draw_rect_2(Framebuffer &fb)
{
    uint16_t wid = fb.width();
    uint16_t hgt = fb.height();
    uint16_t hor = 0;
    uint16_t ver = 0;
    while (true) {
        fb.draw_rect(hor, ver, wid, hgt, Color::white());
        hor += 2;
        ver += 2;
        if (wid <= 4 || hgt <= 4)
            break;
        wid -= 4;
        hgt -= 4;
    }
}


static void fill_rect_1(Framebuffer &fb)
{
    const Color colors[] = {
        Color::red(),    Color::green(),   Color::blue(),   //
        Color::yellow(), Color::magenta(), Color::cyan(),   //
        Color::gray(75), Color::gray(50),  Color::gray(25), //
        Color::white(),
    };
    const int color_cnt = sizeof(colors) / sizeof(colors[0]);

    for (int c_num = 0; c_num < color_cnt; c_num++) {
        fb.fill_rect(0, 0, fb.width(), fb.height(), colors[c_num]);
        test_sleep_ms(100);
    }
}


static void fill_rect_2(Framebuffer &fb)
{
    // Using the "argument" version of the colors means we're getting 0x00
    // or 0xff for each color component. E.g. green(0) is (0x00,0xff,0x00)
    // (from color.h) but green() is (0x00,0x80,0x00) (from color_html.h).
    const Color colors[] = {
        Color::gray(75),  Color::red(0),     Color::green(0), Color::blue(0),
        Color::yellow(0), Color::magenta(0), Color::cyan(0),  Color::white(),
    };
    const int color_cnt = sizeof(colors) / sizeof(colors[0]);

    printf("gray(75) red(0) green(0) blue(0) ");
    printf("yellow(0) magenta(0) cyan(0) white()\n");

    const int ver_sz = fb.height() / color_cnt;
    assert((ver_sz * color_cnt) == fb.height());

    const int hor_sz = fb.width() / color_cnt;
    assert((hor_sz * color_cnt) == fb.width());

    int color = 0;

    for (int ver_blk = 0; ver_blk < color_cnt; ver_blk++) {
        for (int hor_blk = 0; hor_blk < color_cnt; hor_blk++) {
            int hor = hor_blk * hor_sz;
            int ver = ver_blk * ver_sz;
            fb.fill_rect(hor, ver, hor_sz, ver_sz, colors[color]);
            if (++color >= color_cnt)
                color = 0;
        }
        if (++color >= color_cnt)
            color = 0;
    }

    printf("\n");
}


static void fill_rect_3(Framebuffer &fb)
{
    // Recall that the display's color resolution is 5 bits red, 6 bits green,
    // 5 bits blue. In landscape mode we have 320 pixels vertically, which can
    // divide into bands 5 pixels high for 64 levels (6 bits per color) of
    // gray. Blue will change every band, while red and green will change
    // every other band.

    // In the left third, we render bands using only 5 bits of green (5/5/5).
    //      -> this one is the "bandiest" gradient
    // In the middle third, we render bands using 0-100% gray.
    //      -> this one is almost as good as the right third
    // In the right third, we render bands using all 6 bits of green (5/6/5).
    //      -> this one is the smoothest gradient

    // landscape divides nicely
    int band_hgt = fb.height() / 64; // 320 / 64 = 5, 480 / 64 = 7.5
    int band_wid = fb.width() / 3;   // 480 / 3 = 160, 320 / 3 = 106.66

    for (int i = 0; i < 64; i++) {
        printf("band %d:", i);
        // 5 bits each color
        int j = (i * 4) & 0xf8;
        printf(" %d", j);
        fb.fill_rect(0 * band_wid, i * band_hgt, band_wid, band_hgt,
                     Color(j, j, j));
        // percent gray
        int pct = i * 100 / 63;
        printf(" %d", 0xff - (pct * 255 / 100));
        fb.fill_rect(1 * band_wid, i * band_hgt, band_wid, band_hgt,
                     Color::gray(pct));
        // max bits each color
        j = i * 4;
        printf(" %d", j);
        fb.fill_rect(2 * band_wid, i * band_hgt, band_wid, band_hgt,
                     Color(j, j, j));
        printf("\n");
    }
}


static void draw_circle_1(Framebuffer &fb)
{
    fb.draw_circle(100, 100, 100, Color::white());
}


static void draw_circle_2(Framebuffer &fb)
{
    int h = fb.width() / 2;
    int v = fb.height() / 2;
    int r = h < v ? h : v;
    r--;
    fb.draw_circle(h, v, r, Color::red(), Framebuffer::Quadrant::LowerRight);
    fb.line(h + 1, v + 1, h + r, v + r, Color::red());
    fb.draw_circle(h, v, r, Color::lime(), Framebuffer::Quadrant::LowerLeft);
    fb.line(h - 1, v + 1, h - r, v + r, Color::lime());
    fb.draw_circle(h, v, r, Color::blue(), Framebuffer::Quadrant::UpperLeft);
    fb.line(h - 1, v - 1, h - r, v - r, Color::blue());
    fb.draw_circle(h, v, r, Color::white(), Framebuffer::Quadrant::UpperRight);
    fb.line(h + 1, v - 1, h + r, v - r, Color::white());
}


static void draw_circle_aa_1(Framebuffer &fb)
{
    const int h = fb.width() / 2;
    const int v = fb.height() / 2;
    const int r = (h < v ? h : v) - 20;
    fb.draw_circle(h, v, r - 10, Color::white());
    fb.draw_circle_aa(h, v, 8, Color::white(), Color::black());
    fb.draw_circle_aa(h, v, r + 10, Color::white(), Color::black());
}


static void draw_circle_aa_2(Framebuffer &fb)
{
    const int h = fb.width() / 2;
    const int v = fb.height() / 2;
    const int r_max = h < v ? h : v;
    for (int r = 0; r < r_max; r += 4)
        fb.draw_circle_aa(h, v, r, Color::white(), Color::black());
}


// Should result in a gray50 background, a 1-pixel black box near the middle,
// a 1-pixel gray50 box inside that one, then a black-on-white character
static void print_char_1(Framebuffer &fb)
{
    // background
    fb.fill_rect(0, 0, fb.width(), fb.height(), Color::gray(50));
    // somewhere near the middle, not exactly
    int h = fb.width() / 2;
    int v = fb.height() / 2;
    // character and its expected size
    char c = 'A';
    int wid = font.width(c);
    int hgt = font.height();
    // draw black rectangle just outside where the character is expected
    fb.draw_rect(h - 2, v - 2, wid + 4, hgt + 4, Color::black());
    // draw character, leaving one pixel of background around it in the box
    fb.print(h, v, c, font, Color::black(), Color::white());
}


static void print_string_1(Framebuffer &fb)
{
    fb.fill_rect(0, 0, fb.width(), fb.height(), Color::white());

    uint16_t hor = 20;
    uint16_t ver = 20;
    fb.print(hor, ver, "Hello,", font, Color::black(), Color::white());
    ver += font.y_adv;
    fb.print(hor, ver, "world!", font, Color::black(), Color::white());
}


static void print_string_2(Framebuffer &fb)
{
    fb.fill_rect(0, 0, fb.width(), fb.height(), Color::gray(50));

    int hor = fb.width() / 2;
    int ver = 20;
    fb.line(hor, 0, hor, fb.height() - 1, Color::red());

    fb.print(hor, ver, "Hello, world!", font, Color::black(), Color::white(),
             Framebuffer::HAlign::Center);
}


static void print_string_3(Framebuffer &fb)
{
    fb.fill_rect(0, 0, fb.width(), fb.height(), Color::gray(50));

    // thin border around edge lets us see when we plot and edge pixel
    fb.draw_rect(0, 0, fb.width(), fb.height(), Color::black());

    const char *s = "Hello";

    int w = font.width(s);

    Color fg = Color::black();
    Color bg = Color::white();

    // print with one pixel to spare on the right
    int ver = 20;
    int hor = fb.width() - w - 1;
    fb.print(hor, ver, s, font, fg, bg);

    // print right up against the right edge
    ver += font.y_adv + 1;
    hor = fb.width() - w;
    fb.print(hor, ver, s, font, fg, bg);

    // crop the final 'o'
    ver += font.y_adv + 1;
    hor = fb.width() - w + 1;
    fb.print(hor, ver, s, font, fg, bg);

    // print with one pixel to spare on the left
    ver = 20;
    hor = w + 1;
    fb.print(hor, ver, s, font, fg, bg, Framebuffer::HAlign::Right);

    // print right up against the left edge
    ver += font.y_adv + 1;
    hor = w;
    fb.print(hor, ver, s, font, fg, bg, Framebuffer::HAlign::Right);

    // crop the first character
    ver += font.y_adv + 1;
    hor = w - 1;
    fb.print(hor, ver, s, font, fg, bg, Framebuffer::HAlign::Right);

    // print with one pixel to spare below
    ver = fb.height() - font.y_adv - 1;
    hor = fb.width() / 4;
    fb.print(hor, ver, s, font, fg, bg, Framebuffer::HAlign::Center);

    // print right up against the bottom
    ver = fb.height() - font.y_adv;
    hor = 2 * fb.width() / 4;
    fb.print(hor, ver, s, font, fg, bg, Framebuffer::HAlign::Center);

    // doesn't print since it would extend off the bottom
    ver = fb.height() - font.y_adv + 1;
    hor = 3 * fb.width() / 4;
    fb.print(hor, ver, s, font, fg, bg, Framebuffer::HAlign::Center);
}


static void print_string_4(Framebuffer &fb)
{
    const char *s1 = " >";
    const char *s2 = "< ";
    const int s1_wid = font.width(s1);
    const int s2_wid = font.width(s2);
    const uint32_t ms = 0;

    const Color fg = Color::red();
    const Color bg = Color::white();

    fb.fill_rect(0, 0, fb.width(), fb.height(), bg);

    printf("(press any key to stop)\n");

    int v = 0;
    const int v_inc = font.height() / 4;
    while (true) {

        // >>>
        for (int h = -s1_wid; h < fb.width(); h++) {
            fb.print(h, v, s1, font, fg, bg);
            sleep_ms(ms);
        }

        v += v_inc;
        if (v > (fb.height() - font.height()))
            v = 0;

        // <<<
        for (int h = fb.width(); h > -s2_wid; h--) {
            fb.print(h, v, s2, font, fg, bg);
            sleep_ms(ms);
        }

        v += v_inc;
        if (v > (fb.height() - font.height()))
            v = 0;

        if (stop_requested())
            break;
    }

    printf("\n");
}


namespace ImgChar {

static constexpr Font font = roboto_32;
static constexpr char ch[] = "Q";
static constexpr int wid = font.width(ch);
static constexpr int hgt = font.y_adv;
static constexpr Color fg = Color::red();
static constexpr Color bg = Color::gray(80);

static constexpr PixelImage<Pixel565, wid, hgt> img =
    label_img<Pixel565, wid, hgt>(ch, font, fg, bg, 0);

static void run(Framebuffer &fb)
{
    const char *loc = mem_name(&img);

    printf("ImgChar: writing %dw x %dh image from %s at 0x%p (%d bytes)\n",
           img.hdr.wid, img.hdr.hgt, loc, &img, sizeof(img.pixels));

    sleep_ms(100);
    assert(is_xip(&img));

    int hor = 10;
    int ver = 10;

    fb.write(hor, ver, &img.hdr);

    ver += 40;

    printf("ImgChar: printing '%s'\n", ch);

    fb.print(hor, ver, ch, font, fg, bg);
}

} // namespace ImgChar


namespace ImgString {

static constexpr Font font = roboto_32;
static constexpr char msg[] = "Hello, world!";
static constexpr int wid = font.width(msg);
static constexpr int hgt = font.y_adv;
static constexpr Color fg = Color::lime();
static constexpr Color bg = Color::gray(80);

static constexpr PixelImage<Pixel565, wid, hgt> img =
    label_img<Pixel565, wid, hgt>(msg, font, fg, 0, fg, bg);

static void run(Framebuffer &fb)
{
    const char *loc = mem_name(&img);

    printf("ImgString: writing %dw x %dh image from %s at 0x%p (%d bytes)\n",
           img.hdr.wid, img.hdr.hgt, loc, &img, sizeof(img.pixels));

    sleep_ms(100);
    assert(is_xip(&img));

    int hor = 10;
    int ver = 10;

    fb.write(hor, ver, &img.hdr);

    ver += 40;

    printf("ImgString: printing \"%s\"\n", msg);

    fb.print(hor, ver, msg, font, fg, bg);
}

} // namespace ImgString


namespace ImgButton {

// Print array of buttons, each with a box around it:
//  0  1  2  3  4  5  6  7  8  9
// 10 11 12 13 14 15 16 17 18 19
// 20 21 22 23 24 25 26 27 28 29

static constexpr int per_row = 10;
static constexpr int btn_sz = fb_width / per_row;

static constexpr Color fg = Color::black();
static constexpr Color bg = Color::white();
static constexpr int btn_hgt = font.y_adv;

// Using the preprocessor to create the buttons reduces ~150 LOC like this:
//
// static constexpr PixelImage<Pixel565, btn_sz, btn_sz> btn_0 =
//     label_img<Pixel565, btn_sz, btn_sz>("0", font, fg, bg, 1, fg);
// static constexpr PixelImage<Pixel565, btn_sz, btn_sz> btn_0_inv =
//     label_img<Pixel565, btn_sz, btn_sz>("0", font, bg, fg, 1, fg);
//
// static constexpr PixelImage<Pixel565, btn_sz, btn_sz> btn_1 =
//     label_img<Pixel565, btn_sz, btn_sz>("1", font, fg, bg, 1, fg);
// static constexpr PixelImage<Pixel565, btn_sz, btn_sz> btn_1_inv =
//     label_img<Pixel565, btn_sz, btn_sz>("1", font, bg, fg, 1, fg);
//
// ... etc.
//
// to ~30 LOC like this:

#define IMG_MAKE(NUM)                                                       \
    static constexpr PixelImage<Pixel565, btn_sz, btn_sz> btn_##NUM##_nor = \
        label_img<Pixel565, btn_sz, btn_sz>(#NUM, font, fg, bg, 1, fg);     \
    static constexpr PixelImage<Pixel565, btn_sz, btn_sz> btn_##NUM##_inv = \
        label_img<Pixel565, btn_sz, btn_sz>(#NUM, font, bg, fg, 1, fg);

// clang-format off
#define IMG_LIST IMG_MAKE(0)  IMG_MAKE(1)  IMG_MAKE(2)  IMG_MAKE(3)  IMG_MAKE(4)  \
                 IMG_MAKE(5)  IMG_MAKE(6)  IMG_MAKE(7)  IMG_MAKE(8)  IMG_MAKE(9)  \
                 IMG_MAKE(10) IMG_MAKE(11) IMG_MAKE(12) IMG_MAKE(13) IMG_MAKE(14) \
                 IMG_MAKE(15) IMG_MAKE(16) IMG_MAKE(17) IMG_MAKE(18) IMG_MAKE(19) \
                 IMG_MAKE(20) IMG_MAKE(21) IMG_MAKE(22) IMG_MAKE(23) IMG_MAKE(24) \
                 IMG_MAKE(25) IMG_MAKE(26) IMG_MAKE(27) IMG_MAKE(28) IMG_MAKE(29)
// clang-format on

// create the images themselves, two per button
IMG_LIST

#undef IMG_MAKE

// create the array of button pointers
// even indices are normal, odd indices are inverted
#define IMG_MAKE(NUM) &btn_##NUM##_nor.hdr, &btn_##NUM##_inv.hdr,

static const PixelImageHdr *btn_img[60] = {IMG_LIST};

#undef IMG_MAKE
#undef IMG_LIST

static void run(Framebuffer &fb)
{
    // clear screen
    fb.fill_rect(0, 0, fb.width(), fb.height(), bg);

    int hor, ver; // top-left corner of each button

    // draw buttons
    ver = 0;
    for (int r = 0; r < 3; r++) {
        hor = 0;
        for (int c = 0; c < per_row; c++) {
            int btn_num = r * per_row + c;
            assert(0 <= btn_num && btn_num < 30);
            assert(is_xip(btn_img[btn_num * 2]));
            fb.write(hor, ver, btn_img[btn_num * 2]);
            hor += btn_sz;
        }
        ver += btn_sz;
    }
    fb.line(0, btn_sz * 3, fb.width() - 1, btn_sz * 3, fg);

    printf("(press any key to stop)\n");

    // flip random button until a key is pressed
    for (int i = 0;; i++) {
        int btn_num = get_rand_32() % 30; // 0..29
        assert(0 <= btn_num && btn_num < 30);
        hor = btn_sz * (btn_num % 10);
        ver = btn_sz * (btn_num / 10);
        if ((i & 1) == 0)
            fb.write(hor, ver, btn_img[btn_num * 2 + 1]); // inverted
        else
            fb.write(hor, ver, btn_img[btn_num * 2]); // normal
        sleep_ms(100);

        if (stop_requested())
            break;
    }

    printf("\n");
}

} // namespace ImgButton


namespace Label1 {

static constexpr Color bg = Color::white();
static constexpr Font font = roboto_30;

// minimal size, no border
static constexpr char l0_txt[] = "Label0";
static constexpr int l0_thk = 0;
static constexpr int l0_wid = font.width(l0_txt);
static constexpr int l0_hgt = font.y_adv;
static constexpr Color l0_box = Color::black();
static constexpr Color l0_fg = Color::red();
static constexpr Color l0_bg = Color::gray(75);
static constexpr PixelImage<Pixel565, l0_wid, l0_hgt> l0 =
    label_img<Pixel565, l0_wid, l0_hgt>(l0_txt, font, l0_fg, //
                                        l0_thk, l0_box, l0_bg);

// minimal label but with border
static constexpr char l1_txt[] = "Label1";
static constexpr int l1_thk = 1;
static constexpr int l1_wid = font.width(l1_txt) + l1_thk * 2;
static constexpr int l1_hgt = font.y_adv + l1_thk * 2;
static constexpr Color l1_box = Color::black();
static constexpr Color l1_fg = Color::red();
static constexpr Color l1_bg = Color::gray(75);
static constexpr PixelImage<Pixel565, l1_wid, l1_hgt> l1 =
    label_img<Pixel565, l1_wid, l1_hgt>(l1_txt, font, l1_fg, //
                                        l1_thk, l1_box, l1_bg);

// roomier
static constexpr char l2_txt[] = "Label2";
static constexpr int l2_thk = 2;
static constexpr int l2_wid = font.width(l2_txt) + l2_thk * 2 + 10;
static constexpr int l2_hgt = font.y_adv + l2_thk * 2 + 4;
static constexpr Color l2_box = Color::black();
static constexpr Color l2_fg = Color::red();
static constexpr Color l2_bg = Color::gray(75);
static constexpr PixelImage<Pixel565, l2_wid, l2_hgt> l2 =
    label_img<Pixel565, l2_wid, l2_hgt>(l2_txt, font, l2_fg, //
                                        l2_thk, l2_box, l2_bg);
// 3d effect
static constexpr int l3_wid = 100;
static constexpr int l3_hgt = 40;

// up
static constexpr char l3u_txt[] = "Push";
static constexpr int l3u_thk = 2;
static constexpr Color l3u_box = Color::black();
static constexpr Color l3u_fg = Color::black();
static constexpr Color l3u_bg = Color::gray(75);
static constexpr PixelImage<Pixel565, l3_wid, l3_hgt> l3u =
    label_img<Pixel565, l3_wid, l3_hgt>(l3u_txt, font, l3u_fg, //
                                        l3u_thk, l3u_box, l3u_bg);

// down
static constexpr char l3d_txt[] = "Push";
static constexpr int l3d_thk = 4;
static constexpr Color l3d_box = Color::black();
static constexpr Color l3d_fg = Color::white();
static constexpr Color l3d_bg = Color::gray(50);
static constexpr PixelImage<Pixel565, l3_wid, l3_hgt> l3d =
    label_img<Pixel565, l3_wid, l3_hgt>(l3d_txt, font, l3d_fg, //
                                        l3d_thk, l3d_box, l3d_bg);

static void run(Framebuffer &fb)
{
    // clear screen
    fb.fill_rect(0, 0, fb.width(), fb.height(), bg);

    int hor;
    int ver = 1;

    assert(is_xip(&l0) && is_xip(&l1) && is_xip(&l2) && //
           is_xip(&l3u) && is_xip(&l3d));

    // draw labels
    hor = 1;
    fb.write(hor, ver, (PixelImageHdr *)&l0);
    printf("Label0: width=%d height=%d\n", l0.hdr.wid, l0.hdr.hgt);

    hor = fb.width() / 2 - l1.hdr.wid / 2;
    fb.write(hor, ver, (PixelImageHdr *)&l1);
    printf("Label1: width=%d height=%d\n", l1.hdr.wid, l1.hdr.hgt);

    hor = fb.width() - l2.hdr.wid - 1;
    fb.write(hor, ver, (PixelImageHdr *)&l2);
    printf("Label2: width=%d height=%d\n", l2.hdr.wid, l2.hdr.hgt);

    hor = fb.width() / 2 - l3_wid / 2;
    ver = fb.height() / 2 - l3_hgt / 2;

    fb.write(hor, ver, (PixelImageHdr *)&l3u);
    for (int i = 0; i < 5; i++) {
        test_sleep_ms(1000);
        fb.write(hor, ver, (PixelImageHdr *)&l3d);
        test_sleep_ms(500);
        fb.write(hor, ver, (PixelImageHdr *)&l3u);
    }
}

} // namespace Label1


namespace Font1 {

// Create labels for several font sizes and display them.
//
// Change the font used in the first LBL_MAKE() macro.
// Change the sizes used in the LBL_LIST macro.

static constexpr Color fg = Color::black();
static constexpr Color bg = Color::white();

#define LBL_MAKE(Z)                                                   \
    static constexpr char msg_##Z[] = " Roboto " #Z " ";              \
    static constexpr int wid_##Z = roboto_##Z.width(msg_##Z);         \
    static constexpr int hgt_##Z = roboto_##Z.y_adv;                  \
    static constexpr PixelImage<Pixel565, wid_##Z, hgt_##Z> img_##Z = \
        label_img<Pixel565, wid_##Z, hgt_##Z>(msg_##Z, roboto_##Z, fg, bg);

// clang-format off
#define LBL_LIST \
    LBL_MAKE(16) LBL_MAKE(18) LBL_MAKE(20) LBL_MAKE(22) LBL_MAKE(24) \
    LBL_MAKE(26) LBL_MAKE(28) LBL_MAKE(30) LBL_MAKE(32) LBL_MAKE(34) \
    LBL_MAKE(36) LBL_MAKE(38) LBL_MAKE(40) LBL_MAKE(44) LBL_MAKE(48)
// clang-format on

// create the labels
LBL_LIST

#undef LBL_MAKE

#define LBL_MAKE(Z) &img_##Z.hdr,

static const PixelImageHdr *lbl_img[] = {LBL_LIST};
static const int lbl_max = sizeof(lbl_img) / sizeof(lbl_img[0]);

#undef LBL_MAKE
#undef LBL_LIST

static void run(Framebuffer &fb)
{
    const int marg = 10;
    int hor = marg;
    int ver = marg;
    const int sep = 5; // pixels between labels

    Framebuffer::HAlign align = Framebuffer::HAlign::Left;
    for (int i = 0; i < lbl_max; i++) {
        const PixelImageHdr *img = lbl_img[i];
        assert(is_xip(img));
        if (ver + img->hgt > fb.height()) {
            if (align != Framebuffer::HAlign::Left)
                break; // no more room
            hor = fb.width() - marg;
            ver = marg;
            align = Framebuffer::HAlign::Right;
        }
        fb.write(hor, ver, img, align);
        ver = ver + img->hgt + sep;
    }
}

} // namespace Font1


namespace Screen {

static constexpr Color bg = Color::white();
static constexpr Color fg = Color::black();


namespace Nav {

static const Font &font = nav_font; // ~fb_height/11.5
static constexpr int hgt = font.y_adv + 2;
static constexpr int wid = fb_width / 5;

static constexpr char home_txt[] = "HOME";
static constexpr PixelImage<Pixel565, wid, hgt> home_active =
    label_img<Pixel565, wid, hgt>(home_txt, font, fg, 0, fg, bg);
static constexpr PixelImage<Pixel565, wid, hgt> home_inactive =
    label_img<Pixel565, wid, hgt>(home_txt, font, fg, 1, fg, bg);

static constexpr char loco_txt[] = "LOCO";
static constexpr PixelImage<Pixel565, wid, hgt> loco_active =
    label_img<Pixel565, wid, hgt>(loco_txt, font, fg, 0, fg, bg);
static constexpr PixelImage<Pixel565, wid, hgt> loco_inactive =
    label_img<Pixel565, wid, hgt>(loco_txt, font, fg, 1, fg, bg);

static constexpr char func_txt[] = "FUNC";
static constexpr PixelImage<Pixel565, wid, hgt> func_active =
    label_img<Pixel565, wid, hgt>(func_txt, font, fg, 0, fg, bg);
static constexpr PixelImage<Pixel565, wid, hgt> func_inactive =
    label_img<Pixel565, wid, hgt>(func_txt, font, fg, 1, fg, bg);

static constexpr char prog_txt[] = "PROG";
static constexpr PixelImage<Pixel565, wid, hgt> prog_active =
    label_img<Pixel565, wid, hgt>(prog_txt, font, fg, 0, fg, bg);
static constexpr PixelImage<Pixel565, wid, hgt> prog_inactive =
    label_img<Pixel565, wid, hgt>(prog_txt, font, fg, 1, fg, bg);

static constexpr char more_txt[] = "MORE";
static constexpr PixelImage<Pixel565, wid, hgt> more_active =
    label_img<Pixel565, wid, hgt>(more_txt, font, fg, 0, fg, bg);
static constexpr PixelImage<Pixel565, wid, hgt> more_inactive =
    label_img<Pixel565, wid, hgt>(more_txt, font, fg, 1, fg, bg);

static void draw(Framebuffer &fb, int active)
{
    if (active == 0)
        fb.write(0 * wid, 0, (const PixelImageHdr *)&home_active);
    else
        fb.write(0 * wid, 0, (const PixelImageHdr *)&home_inactive);

    if (active == 1)
        fb.write(1 * wid, 0, (const PixelImageHdr *)&loco_active);
    else
        fb.write(1 * wid, 0, (const PixelImageHdr *)&loco_inactive);

    if (active == 2)
        fb.write(2 * wid, 0, (const PixelImageHdr *)&func_active);
    else
        fb.write(2 * wid, 0, (const PixelImageHdr *)&func_inactive);

    if (active == 3)
        fb.write(3 * wid, 0, (const PixelImageHdr *)&prog_active);
    else
        fb.write(3 * wid, 0, (const PixelImageHdr *)&prog_inactive);

    if (active == 4)
        fb.write(4 * wid, 0, (const PixelImageHdr *)&more_active);
    else
        fb.write(4 * wid, 0, (const PixelImageHdr *)&more_inactive);
}

} // namespace Nav


namespace Id {

static const Font &font = id_font; // ~fb_height/6.67
static constexpr int ver = 50;
static constexpr int hgt = font.y_adv;

static void draw(Framebuffer &fb, int num)
{
    char num_str[16];
    snprintf(num_str, sizeof(num_str), "%d", num);
    fb.print(fb.width() / 2, ver, num_str, font, fg, bg,
             Framebuffer::HAlign::Center);
}

} // namespace Id


namespace Toots {

static const Font &font = toots_font; // ~fb_height/9.4
static constexpr int hgtx = 5;          // extra height above and below text
static constexpr int hgt = font.y_adv + 2 * hgtx;
static constexpr int marg = 1; // distance from edges of screen
static constexpr int wid = fb_width / 4;

static constexpr char lights_str[] = "Lights";
static constexpr PixelImage<Pixel565, wid, hgt> lights_img =
    label_img<Pixel565, wid, hgt>(lights_str, font, fg, 1, fg, bg);

static constexpr char engine_str[] = "Engine";
static constexpr PixelImage<Pixel565, wid, hgt> engine_img =
    label_img<Pixel565, wid, hgt>(engine_str, font, fg, 1, fg, bg);

static constexpr char horn_str[] = "Horn";
static constexpr PixelImage<Pixel565, wid, hgt> horn_img =
    label_img<Pixel565, wid, hgt>(horn_str, font, fg, 1, fg, bg);

static constexpr char bell_str[] = "Bell";
static constexpr PixelImage<Pixel565, wid, hgt> bell_img =
    label_img<Pixel565, wid, hgt>(bell_str, font, fg, 1, fg, bg);

static constexpr char rev_str[] = "REV";
static constexpr PixelImage<Pixel565, wid, hgt> rev_img =
    label_img<Pixel565, wid, hgt>(rev_str, font, fg, 1, fg, bg);

static constexpr char stop_str[] = "STOP";
static constexpr PixelImage<Pixel565, wid, hgt> stop_img =
    label_img<Pixel565, wid, hgt>(stop_str, font, fg, 1, fg, bg);

static constexpr char fwd_str[] = "FWD";
static constexpr PixelImage<Pixel565, wid, hgt> fwd_img =
    label_img<Pixel565, wid, hgt>(fwd_str, font, fg, 1, fg, bg);

static void draw(Framebuffer &fb)
{
    int ver = 50;
    int hor = marg;

    fb.write(hor, ver, (const PixelImageHdr *)&lights_img);
    ver += hgt + marg;
    fb.write(hor, ver, (const PixelImageHdr *)&engine_img);
    ver = 50;
    hor = fb.width() - marg - wid;
    fb.write(hor, ver, (const PixelImageHdr *)&horn_img);
    ver += hgt + marg;
    fb.write(hor, ver, (const PixelImageHdr *)&bell_img);
    ver = fb.height() - marg - hgt;
    hor = marg;
    fb.write(hor, ver, (const PixelImageHdr *)&rev_img);
    hor = fb.width() / 2 - wid / 2;
    fb.write(hor, ver, (const PixelImageHdr *)&stop_img);
    hor = fb.width() - marg - wid;
    fb.write(hor, ver, (const PixelImageHdr *)&fwd_img);
}

} // namespace Toots


namespace Slider {

static const Font &font = slider_font; // ~fb_height/9.4
static constexpr int hgtx = 5;          // extra height above and below text
static constexpr int hgt = font.y_adv + 2 * hgtx;
static constexpr int marg = 1;                  // distance from edges of screen
static constexpr int wid = fb_width - 2 * marg; // overall, |-|slider|+|
static constexpr int wid_1 = hgt;               // width of -/+ boxes
static constexpr int wid_2 = wid - 2 * wid_1 + 2; // width of slider area

static constexpr char arrows_str[] = "<<<<<< Speed >>>>>>";
static constexpr PixelImage<Pixel565, wid_2, hgt> arrows_img =
    label_img<Pixel565, wid_2, hgt>(arrows_str, font, fg, 1, fg, bg);

static constexpr char minus_str[] = "-";
static constexpr PixelImage<Pixel565, wid_1, hgt> minus_img =
    label_img<Pixel565, wid_1, hgt>(minus_str, font, fg, 1, fg, bg);

static constexpr char plus_str[] = "+";
static constexpr PixelImage<Pixel565, wid_1, hgt> plus_img =
    label_img<Pixel565, wid_1, hgt>(plus_str, font, fg, 1, fg, bg);

static void draw(Framebuffer &fb)
{
    int ver = fb_height * 5 / 8;
    int hor = marg;
    fb.write(hor, ver, (const PixelImageHdr *)&minus_img);
    hor += wid_1 - 1;
    fb.write(hor, ver, (const PixelImageHdr *)&arrows_img);
    hor += wid_2 - 1;
    fb.write(hor, ver, (const PixelImageHdr *)&plus_img);
}

} // namespace Slider

static void run(Framebuffer &fb)
{
    fb.fill_rect(0, 0, fb.width(), fb.height(), bg);

    Nav::draw(fb, 0);
    Toots::draw(fb);
    Id::draw(fb, 7956);
    Slider::draw(fb);

    for (int i = 0; i < 5; i++) {
        for (int j = 0; j < 5; j++) {
            Nav::draw(fb, j);
            test_sleep_ms(1000);
        }
    }
    Nav::draw(fb, 0);
}

} // namespace Screen


namespace ImgUpdate {

// This shows:
//
// Filling the background takes ~2.3 msec for 100w x 50h image
// --> Fill at ~2.1 Mpix/sec
//
// Rendering a zero in 32pt roboto (13w x 19h) takes ~460 usec
// --> Render at ~0.54 Mpix/sec
//
// Rendering a four-digit number in a 100w x 50h image takes ~4.2 msec
// --> Rendering to ram, and writing over spi, take roughly the same time
//
// If we didn't fill the entire background, but just the area around the
// text, four zeros should take ~3.7 msec.
//
// We might want to pre-render each digit and draw numbers by dma-ing each
// digit from flash.

static constexpr Font font = roboto_32;
static constexpr int wid = 100;
static constexpr int hgt = 50;
static constexpr Color fg = Color::lime();
static constexpr Color bg = Color::gray(80);

static PixelImage<Pixel565, wid, hgt> img;

static void run(Framebuffer &fb)
{
    const char *msgs[] = {"", "0", "00", "000", "0000", "00000"};

    assert(is_ram(&img));

    for (int i = 0; i < 6; i++) {

        uint32_t t0 = time_us_32();

        label_img<Pixel565>(&img.hdr, msgs[i], font, fg, 0, fg, bg);

        uint32_t t1 = time_us_32();

        printf("ImgUpdate: created %dw x %dh image for \"%s\" in %lu usec\n",
               img.hdr.wid, img.hdr.hgt, msgs[i], t1 - t0);

        printf("ImgUpdate: writing %dw x %dh image for \"%s\" at 0x%p (%d bytes)\n",
               img.hdr.wid, img.hdr.hgt, msgs[i], &img, sizeof(img.pixels));

        int hor = 100;
        int ver = 100;

        fb.write(hor, ver, &img.hdr);

        test_sleep_ms(1000);
    }
}

} // namespace ImgUpdate


namespace ImgDigits {

// Pre-render digits 0-9 and use that to render integers.
//
// In roboto_30, overhead is about 35 usec, and each digit adds a few usec.
// "1234" takes 40 usec, and "123456789" takes 60 usec. This is just to
// start the dma, then it continues to run after this returns.

static constexpr Font font = roboto_30;
static constexpr int hgt = font.y_adv;
static constexpr Color fg = Color::red();
static constexpr Color bg = Color::white();

// Use preprocessor to create an image for each digit 0-9. Something using
// templates or constexpr functions would be better, but this works and is
// straightforward enough.

#define IMG_MAKE(N, F, FG, BG)                                            \
    static constexpr PixelImage<Pixel565, F.width(#N), F.y_adv> img_##N = \
        label_img<Pixel565, F.width(#N), F.y_adv>(#N, F, FG, BG);

// clang-format off
#define IMG_LIST(F, FG, BG) IMG_MAKE(0, F, FG, BG) IMG_MAKE(1, F, FG, BG) \
                            IMG_MAKE(2, F, FG, BG) IMG_MAKE(3, F, FG, BG) \
                            IMG_MAKE(4, F, FG, BG) IMG_MAKE(5, F, FG, BG) \
                            IMG_MAKE(6, F, FG, BG) IMG_MAKE(7, F, FG, BG) \
                            IMG_MAKE(8, F, FG, BG) IMG_MAKE(9, F, FG, BG)
// clang-format on

// Expand to create all ten images
IMG_LIST(font, fg, bg)

// Clean up macros
#undef IMG_MAKE
#undef IMG_LIST

static const PixelImageHdr *digit_img[10] = {
    &img_0.hdr, &img_1.hdr, &img_2.hdr, &img_3.hdr, &img_4.hdr,
    &img_5.hdr, &img_6.hdr, &img_7.hdr, &img_8.hdr, &img_9.hdr,
};

// cast to pass to Framebuffer::write()
//static const void **dig_img = reinterpret_cast<const void **>(digit_img);


static void run(Framebuffer &fb)
{
    const int nums[] = {0,     1,      12,      123,      1234,
                        12345, 123456, 1234567, 12345678, 123456789};
    const int nums_max = sizeof(nums) / sizeof(nums[0]);
    const int hor = 100;
    const int ver = 100;
    const int hgt = digit_img[0]->hgt;

    // all digits should be in flash
    for (int i = 0; i < 10; i++)
        assert(is_xip(digit_img[i]));

    for (int i = 0; i < nums_max; i++) {
        uint32_t t0 = time_us_32();
        fb.write(hor, ver, nums[i], digit_img, Framebuffer::HAlign::Center);
        uint32_t t1 = time_us_32();
        // 'line' includes the start and end points
        fb.line(hor, ver - hgt, hor, ver + hgt + hgt - 1, Color::lime());
        printf("ImgDigits: wrote image for %d in %lu usec\n", nums[i], t1 - t0);
        test_sleep_ms(1000);
    }
}

} // namespace ImgDigits
