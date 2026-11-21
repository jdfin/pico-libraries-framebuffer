#pragma once

#include <cassert>
#include <cstdint>
// pico
#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "pico/stdlib.h"
// framebuffer
#include "framebuffer/color.h"
#include "framebuffer/font.h"
#include "framebuffer/framebuffer.h"
#include "framebuffer/pixel_565.h"
#include "framebuffer/tft_if.h"


// It's not difficult to handle either 8-bit or 16-bit pixel transfers, but
// the code is simpler if we just always require 16-bit pixel transfers.
static_assert(Pixel565::xfer_size == 16, "Tft: Pixel565::xfer_size must be 16");


class Tft : public Framebuffer
{

public:

    // 'io' provides all panel I/O (see framebuffer/tft_if.h) and must
    // outlive this Tft. 'bk_pin', if >= 0, is driven with PWM for variable
    // brightness() - see the .cpp for the slice/wrap/clkdiv setup.
    //
    // The constructor only stores parameters - it's safe to construct a
    // Tft (or board subclass) as a static/global object. All the actual
    // hardware setup (io.init(), rst/backlight GPIO and PWM, DMA channel
    // claim) is deferred to init() below, same reasoning as TftIf::init().
    Tft(TftIf &io, int rst_pin, int bk_pin, int width, int height,
        void *work = nullptr, int work_bytes = 0);

    virtual ~Tft();

    // Resets and initializes the panel. Every override must call Tft::init()
    // first (it has a body despite being pure virtual - see the .cpp) to run
    // the deferred hardware setup mentioned above, before hw_reset() and its
    // own vendor register sequence.
    virtual void init() = 0;

    void hw_reset(int pulse_us);

    // brightness_pct: 0..100, PWM'd on bk_pin (see constructor)
    virtual void brightness(int brightness) override;

    int spi_freq() const
    {
        return _io.freq();
    }

    virtual void set_rotation(Rotation r) override;

    virtual void pixel(int h, int v, const Color c) override;

    void hline(int h, int v, int wid, const Color c);

    void vline(int h, int v, int hgt, const Color c);

    // line from one absolute point to another
    virtual void line(int h1, int v1, int h2, int v2, const Color c) override;

    virtual void draw_rect(int h, int v, int wid, int hgt,
                           const Color c) override;

    virtual void fill_rect(int h, int v, int wid, int hgt,
                           const Color c) override;

    // Write array of pixels to screen.
    virtual void write(int hor, int ver, const PixelImageHdr *image,
                       HAlign align = HAlign::Left) override;

    virtual void write(int hor, int ver, int num, const PixelImageHdr *dig[10],
                       HAlign align = HAlign::Left, //
                       int *wid = nullptr, int *hgt = nullptr) override;

    // print character to screen
    virtual void print(int h, int v, char c, const Font &font, //
                       const Color fg, const Color bg,
                       HAlign align = HAlign::Left) override;

    // Wait for all pending dma operations to complete. Never waits forever:
    // if the dma stops making progress, see recover().
    virtual void wait_idle() override
    {
        wait_progress(false);
    }

    virtual bool read_reg(uint8_t cmd, uint8_t *buf, int count) override;

    // recoveries here plus the transport's own (see TftIf::errors())
    virtual int errors() const override
    {
        return _recoveries + _io.errors();
    }

protected:

    // command bytes common to many controllers
    //static constexpr uint8_t SLPOUT = 0x11;
    //static constexpr uint8_t GAMMASET = 0x26;
    //static constexpr uint8_t DISPON = 0x29;
    static constexpr uint8_t CASET = 0x2a;
    static constexpr uint8_t RASET = 0x2b;
    static constexpr uint8_t RAMWR = 0x2c;
    //static constexpr uint8_t RGBSET = 0x2d;
    static constexpr uint8_t MADCTL = 0x36;
    //static constexpr uint8_t PIXSET = 0x3a;
    //static constexpr uint8_t SETTS = 0x44;
    //static constexpr uint8_t FRMCTL = 0xb1;
    //static constexpr uint8_t DISPCTL = 0xb6;
    //static constexpr uint8_t PWRCTL1 = 0xc0;
    //static constexpr uint8_t PWRCTL2 = 0xc1;
    //static constexpr uint8_t VCOMCTL1 = 0xc5;
    //static constexpr uint8_t VCOMCTL2 = 0xc7;
    //static constexpr uint8_t PWRCTLA = 0xcb;
    //static constexpr uint8_t PWRCTLB = 0xcf;
    //static constexpr uint8_t POSGAMMA = 0xe0;
    //static constexpr uint8_t NEGGAMMA = 0xe1;
    //static constexpr uint8_t DRVTMGA = 0xe8;
    //static constexpr uint8_t DRVTGMB = 0xea;
    //static constexpr uint8_t PWRSEQCTL = 0xed;
    //static constexpr uint8_t EN3G = 0xf2;
    //static constexpr uint8_t PMPCTL = 0xf7;

    TftIf &_io;

    // hardware reset
    int _rst_pin;

    static constexpr bool rst_assert = false;
    static constexpr bool rst_deassert = true;

    static constexpr bool gpio_in = false;
    static constexpr bool gpio_out = true;

    // backlight
    int _bk_pin;

    typedef PixelImage<Pixel565, 0, 0> PixelImage565;

    uint _dma_ch;
    dma_channel_config _dma_cfg;

    // Nothing in the library may wait forever. wait_progress() waits for
    // either the op queue to have space (full_only) or all dma to finish
    // (!full_only), but gives up on the wait if the dma makes no progress for
    // stall_ms - neither the queue's head nor the dma's remaining transfer
    // count moving - and calls recover(). A single op can take a while (a
    // full-screen fill at a low bus rate) but its transfer count keeps
    // moving, so this only trips when something is really stuck.
    static constexpr uint32_t stall_ms = 500;
    void wait_progress(bool full_only);

    // Abandon all queued and in-progress dma, drop the queue's contents, and
    // resynchronize the transport. The screen contents are left however far
    // things got, but the driver is usable again. Counted in errors().
    void recover();
    volatile int _recoveries;

    volatile bool _dma_running; // main/isr shared

    bool busy() const
    {
        return _dma_running;
    }

    void busy(bool bz)
    {
        _dma_running = bz;
    }

    volatile uint16_t _dma_pixel; // isr/dma shared

    // DMA interrupts: The mux in dma_x.c handles dma interrupts. Calling
    // dmax_irqn_set_channel_handler() connects our handler to interrupts for
    // our channel. When we connect to the mux, we provide a intptr_t argument
    // that is passed back to the handler on each interrupt. We use 'this' so
    // the static handler (dma_raw_handler) can call the instance method
    // (dma_handler).

    // static handler called by dma_x.c
    static void dma_raw_handler(intptr_t arg)
    {
        ((Tft *)arg)->dma_handler();
    }

    // instance method called by static handler
    void dma_handler();

    // Calculate MADCTL value for current rotation.
    // The value is specific to how the chip is wired to the panel.
    // Our convention is that portrait mode has the cable at the bottom, and
    // landscape mode has the cable on the right. portrait2 and landscape2
    // are the flipped versions of those.
    // If T, B are physical top and bottom, and L, R are physical left and
    // right, then the bits work like this:
    //   80 MY  row address order (0=T->B, 1=B->T)
    //   40 MX  column address order (0=L->R, 1=R->L)
    //   20 MV  row/column exchange (0=Inc X, 1=Inc Y)
    // Rest of the bits are constants for a particular panel.
    //   10 ML  vertical refresh order (always 0)
    //   08 RGB RGB-BGR order (might be 0 or 1)
    //   04 MH  horizontal refresh order (always 0)
    virtual uint8_t madctl() const = 0;

    // Working buffer used to render character. Any size is okay, but bigger
    // means fewer transfers. Supplied to constructor.
    static_assert(sizeof(Pixel565) == sizeof(uint16_t));
    Pixel565 *_pix_buf;
    int _pix_buf_len; // number of pixels

    // write_cmds() takes an array of uint16_t. Each entry uses the upper
    // byte to indicate command, data, or delay, and the lower byte is an
    // associated value. The wr_* constants are or'ed into the upper byte,
    // and a byte of command, data, or delay value is in the lower byte.

    static constexpr uint16_t wr_data = 0x0000;     // lsb is data
    static constexpr uint16_t wr_cmd = 0x0100;      // lsb is command
    static constexpr uint16_t wr_delay_ms = 0x0200; // lsb is ms
    static constexpr uint16_t wr_mask = 0xff00;

    void write_cmds(const uint16_t *b, int b_len);

    void set_window(uint16_t hor, uint16_t ver, uint16_t wid, uint16_t hgt);

    // async support

    static const int op_max = 64;

    int _ops_stall_cnt; // times we had to wait for space in _ops[]

    enum class AsyncOp : uint8_t { None, Fill, Copy, Max };

    volatile struct {
        AsyncOp op;
        uint16_t hor, ver; // top left corner
        uint16_t wid, hgt; // rectangle to fill or copy
        union {
            uint16_t pixel;     // pixel to fill with
            const void *pixels; // pixels to copy from
        };
    } _ops[op_max]; // main/isr shared

    volatile int _op_next; // index of next command to execute (main/isr shared)
    volatile int _op_free; // index of next free slot (main/isr shared)
    // op_next == op_free means empty
    bool ops_empty()
    {
        return _op_next == _op_free;
    }
    // op_free + 1 == op_next (mod op_max) means full
    bool ops_full()
    {
        return ((_op_free + 1) % op_max) == _op_next;
    }
    void op_next_inc()
    {
        _op_next = ((_op_next + 1) % op_max);
    }
    void op_free_inc()
    {
        _op_free = ((_op_free + 1) % op_max);
    }
};
