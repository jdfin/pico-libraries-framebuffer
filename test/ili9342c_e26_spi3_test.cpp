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
#include "framebuffer/tft_spi3_if.h"
//
#include "ili9342c_e26_spi3_cfg.h"

// Same E26 module as ili9342c_e26_test, but strapped for 3-wire 9-bit
// serial (IM = 1101) and driven by TftSpi3If instead of TftPar8If. The
// Ili9342c driver (init()/madctl()) is unchanged; only the transport
// differs. See ili9342c_e26_spi3_cfg.h for the wiring.

// SCL Hz; ILI9342C allows up to 10 MHz for serial writes (100 ns cycle).
// Kept well below that for flying leads - the parallel hookup was
// unreliable near its rated speed. Raise it once things work.
static constexpr float spi3_baud_request = 10'000'000;

static PIO const spi3_pio = pio0;

// How long to wait for a USB serial terminal before running stand-alone.
static constexpr uint32_t usb_wait_ms = 30'000;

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

    // Wait for a serial terminal, but not forever: if none connects within
    // usb_wait_ms, run without one (fb_tests_run() goes straight to run_all).
    const absolute_time_t usb_wait_end = make_timeout_time_ms(usb_wait_ms);
    while (!stdio_usb_connected() && !time_reached(usb_wait_end)) {
        tight_loop_contents();
        SysLed::loop();
    }
    const bool usb_connected = stdio_usb_connected();

    sleep_ms(10);

    SysLed::off();

    printf("\n");
    printf("ili9342c_e26_spi3_test\n");
    printf("\n");

    // spi3.pio runs mode 0 (SCL idles low, data sampled on the rising
    // edge), which is what the ILI9342C expects.
    TftSpi3If io(spi3_pio, fb_sda_gpio, fb_scl_gpio, fb_cs_gpio,
                 spi3_baud_request);

    // Framebuffer's constructor takes the panel's physical (portrait) shape;
    // fb_width/fb_height above are the landscape logical size used by
    // fb_tests.h's layout math, so they're swapped here.
    Ili9342c fb(io, fb_rst_gpio, fb_led_gpio, fb_height, fb_width, work, work_bytes);

    // spi_freq() isn't valid until fb.init() has run - that's what actually
    // calls down to TftSpi3If::init(), which computes it.
    fb.init();

    int spi3_baud_actual = fb.spi_freq();
    int spi3_rate_max = spi3_baud_actual / 9; // 9 bits per byte
    printf("spi3: requested %d Hz, got %d Hz (max %d bytes/sec)\n",
           (int)spi3_baud_request, spi3_baud_actual, spi3_rate_max);

    // Turning on the backlight shows whatever happens to be in RAM
    // (previously displayed or random junk), so we fill the screen with
    // something first; fb_tests_run() turns the backlight on (to its own
    // default) once that's done.

    reinit_screen(fb); // set rotation, fill background

#if defined(PICO_CALC_V1)
    // No PWM backlight on this board (see the cfg header): just turn it on.
    gpio_init(fb_bl_gpio);
    gpio_set_dir(fb_bl_gpio, GPIO_OUT);
    gpio_put(fb_bl_gpio, 1);
#endif

    fb_tests_run(fb, !usb_connected);
    return 0;
}
