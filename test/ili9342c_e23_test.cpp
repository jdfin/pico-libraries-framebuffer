
#include "framebuffer/ili9342c.h"

#include <cstdio>
// pico
#include "hardware/pio.h"
#include "pico/stdio.h"
#include "pico/stdio_usb.h"
#include "pico/stdlib.h"
// misc
#include "misc/sys_led.h"
// framebuffer
#include "framebuffer/font.h"
#include "framebuffer/roboto.h"
#include "framebuffer/tft_par8_if.h"
//
#include "ili9342c_e23_cfg.h"

// bytes/sec on the bus; ILI9342C allows up to ~15 MHz (66 ns write cycle)
static constexpr float byte_hz_request = 10'000'000;

static constexpr int fb_width = 320;
static constexpr int fb_height = 240;
static const Font &font = roboto_24;           // height/10
static const Font &nav_font = roboto_20;        // ~fb_height/11.5
static const Font &id_font = roboto_36;         // ~fb_height/6.67
static const Font &toots_font = roboto_26;      // ~fb_height/9.4
static const Font &slider_font = roboto_26;     // ~fb_height/9.4

static constexpr int work_bytes = 128;
static uint8_t work[work_bytes];

#include "fb_tests.h"


int main()
{
    stdio_init_all();

    SysLed::init();
    SysLed::pattern(50, 950);

    while (!stdio_usb_connected()) {
        tight_loop_contents();
        SysLed::loop();
    }

    sleep_ms(10);

    SysLed::off();

    printf("\n");
    printf("ili9342c_e23_test\n");
    printf("\n");

    TftPar8If io(pio0, fb_d0_gpio, fb_wrx_gpio, fb_rdx_gpio, fb_csx_gpio,
                 fb_dcx_gpio, byte_hz_request);

    // Framebuffer's constructor takes the panel's physical (portrait) shape;
    // fb_width/fb_height above are the landscape logical size used by
    // fb_tests.h's layout math, so they're swapped here.
    Ili9342c fb(io, fb_rst_gpio, fb_led_gpio, fb_height, fb_width, work, work_bytes);

    // spi_freq() isn't valid until fb.init() has run - that's what actually
    // calls down to TftPar8If::init(), which computes it.
    fb.init();

    printf("par8: requested %d Hz, got %d Hz (max %d bytes/sec)\n",
           (int)byte_hz_request, fb.spi_freq(), fb.spi_freq());

    // Turning on the backlight (where there is control) shows whatever happens to be in RAM
    // (previously displayed or random junk), so we fill the screen with
    // something first; fb_tests_run() turns the backlight on (to its own
    // default) once that's done.

    reinit_screen(fb); // set rotation, fill background

    fb_tests_run(fb);
    return 0;
}
