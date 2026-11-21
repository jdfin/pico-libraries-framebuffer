#include "framebuffer/tft_par8_if.h"

#include "par8.pio.h"
#include <cassert>
// pico
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "pico/stdlib.h"
#include "pico/time.h"


TftPar8If::TftPar8If(PIO pio, int d0_pin, int wr_pin, int rd_pin, int cs_pin,
                     int dc_pin, float byte_hz) :
    _pio(pio),
    _d0_pin(d0_pin),
    _wr_pin(wr_pin),
    _rd_pin(rd_pin),
    _cs_pin(cs_pin),
    _dc_pin(dc_pin),
    _byte_hz(byte_hz),
    _sm(0),
    _offset(0),
    _sm_config(),
    _bits(0),
    _freq(0),
    _errors(0)
{
}


void TftPar8If::init()
{
    assert(_d0_pin >= 0 && _d0_pin + 7 < (int)NUM_BANK0_GPIOS);
    assert(_wr_pin >= 0 && _cs_pin >= 0 && _dc_pin >= 0);

    if (_rd_pin >= 0) {
        gpio_init(_rd_pin);
        gpio_put(_rd_pin, true);
        gpio_set_dir(_rd_pin, GPIO_OUT);
    }

    gpio_init(_cs_pin);
    gpio_put(_cs_pin, cs_deassert);
    gpio_set_dir(_cs_pin, GPIO_OUT);

    gpio_init(_dc_pin);
    gpio_put(_dc_pin, dc_command);
    gpio_set_dir(_dc_pin, GPIO_OUT);

    _sm = pio_claim_unused_sm(_pio, true);
    _offset = pio_add_program(_pio, &par8_program);
    _sm_config = par8_get_config(_offset, _d0_pin, _wr_pin, _byte_hz);

    const uint32_t d_mask = 0xffu << _d0_pin;
    const uint32_t wr_mask = 1u << _wr_pin;

    for (int i = 0; i < 8; i++)
        pio_gpio_init(_pio, _d0_pin + i);
    pio_gpio_init(_pio, _wr_pin);

    // idle: WRX high, data low, then make them outputs
    pio_sm_set_pins_with_mask(_pio, _sm, wr_mask, d_mask | wr_mask);
    pio_sm_set_consecutive_pindirs(_pio, _sm, _d0_pin, 8, true);
    pio_sm_set_consecutive_pindirs(_pio, _sm, _wr_pin, 1, true);

    set_bits(8);

    // Read the achieved divider back from the SM, same as TftSpi3If does,
    // rather than duplicating the float-to-fixed-point rounding.
    uint32_t clkdiv_reg = _pio->sm[_sm].clkdiv;
    uint32_t div_int =
        (clkdiv_reg & PIO_SM0_CLKDIV_INT_BITS) >> PIO_SM0_CLKDIV_INT_LSB;
    uint32_t div_frac8 =
        (clkdiv_reg & PIO_SM0_CLKDIV_FRAC_BITS) >> PIO_SM0_CLKDIV_FRAC_LSB;
    float divisor = (float)div_int + (float)div_frac8 / 256.0f;
    float sm_hz = (float)clock_get_hz(clk_sys) / divisor;
    _freq = (int)(sm_hz / par8_cycles_per_byte);
}


// Waits until everything pushed has been fully clocked out: fifo empty, and
// the state machine is back to stalling on the "out" (which comes after the
// WRX rising edge of the last byte).
//
// This can be called from the DMA interrupt handler, so it must not be able
// to wait forever: after io_timeout_us it gives up, counts the failure,
// resynchronizes the state machine (see recover()), and returns false.
bool TftPar8If::wait_sm_idle()
{
    const absolute_time_t end = make_timeout_time_us(io_timeout_us);
    while (!pio_sm_is_tx_fifo_empty(_pio, _sm)) {
        if (time_reached(end)) {
            timed_out();
            return false;
        }
        tight_loop_contents();
    }
    _pio->fdebug = 1u << (PIO_FDEBUG_TXSTALL_LSB + _sm);
    while (!(_pio->fdebug & (1u << (PIO_FDEBUG_TXSTALL_LSB + _sm)))) {
        if (time_reached(end)) {
            timed_out();
            return false;
        }
        tight_loop_contents();
    }
    return true;
}


// Push one word to the state machine, waiting (bounded) for fifo space. On
// timeout the word is dropped; see wait_sm_idle().
void TftPar8If::put(uint32_t word)
{
    const absolute_time_t end = make_timeout_time_us(io_timeout_us);
    while (pio_sm_is_tx_fifo_full(_pio, _sm)) {
        if (time_reached(end)) {
            timed_out();
            return;
        }
        tight_loop_contents();
    }
    pio_sm_put(_pio, _sm, word);
}


bool TftPar8If::read_reg(uint8_t cmd, uint8_t *buf, int count)
{
    if (_rd_pin < 0)
        return false;

    wait_sm_idle();

    const uint32_t d_mask = 0xffu << _d0_pin;
    const uint32_t wr_mask = 1u << _wr_pin;

    // Take the data lines and WRX away from the PIO. The levels the PIO last
    // drove are what the pads show when handed back, and WRX was high.
    for (int i = 0; i < 8; i++)
        gpio_set_function(_d0_pin + i, GPIO_FUNC_SIO);
    gpio_set_function(_wr_pin, GPIO_FUNC_SIO);
    gpio_put_masked(d_mask | wr_mask, ((uint32_t)cmd << _d0_pin) | wr_mask);
    gpio_set_dir_out_masked(d_mask | wr_mask);

    // Write the command: D/CX low, data stable, WRX low then high. These
    // delays are much longer than the datasheet's minimums (tens of ns) on
    // purpose; this path is only for diagnostics.
    gpio_put(_dc_pin, dc_command);
    gpio_put(_cs_pin, cs_assert);
    sleep_us(1);
    gpio_put(_wr_pin, false);
    sleep_us(1);
    gpio_put(_wr_pin, true);
    sleep_us(1);

    // Release the data lines and read: D/CX high, then RDX low, sample while
    // the controller drives the bus, RDX high.
    gpio_set_dir_in_masked(d_mask);
    gpio_put(_dc_pin, dc_data);
    for (int i = 0; i < count; i++) {
        gpio_put(_rd_pin, false);
        sleep_us(1);
        buf[i] = (uint8_t)((gpio_get_all() & d_mask) >> _d0_pin);
        gpio_put(_rd_pin, true);
        sleep_us(1);
    }
    gpio_put(_cs_pin, cs_deassert);

    // Give everything back to the PIO and restart it from a known state.
    // (The PIO's own pin directions were set in init() and are unaffected by
    // the SIO direction changes above.)
    for (int i = 0; i < 8; i++)
        pio_gpio_init(_pio, _d0_pin + i);
    pio_gpio_init(_pio, _wr_pin);
    if (_bits != 0) {
        pio_sm_init(_pio, _sm, _offset, &_sm_config);
        pio_sm_set_enabled(_pio, _sm, true);
    }
    return true;
}


void TftPar8If::timed_out()
{
    _errors = _errors + 1;
    recover();
}


// Restart the state machine from a known state (empty fifo, back at the top
// of the program, current autopull threshold) and deassert chip select.
// Safe to call at any time, including from interrupt context.
void TftPar8If::recover()
{
    if (_bits != 0) {
        pio_sm_init(_pio, _sm, _offset, &_sm_config);
        pio_sm_set_enabled(_pio, _sm, true);
    }
    gpio_put(_cs_pin, cs_deassert);
}


// Set autopull threshold: 8 (one byte per fifo entry) or 16 (one pixel).
void TftPar8If::set_bits(uint bits)
{
    assert(bits == 8 || bits == 16);
    if (bits == _bits)
        return;
    if (_bits != 0)
        wait_sm_idle();
    _bits = bits;
    sm_config_set_out_shift(&_sm_config, false, true, bits);
    pio_sm_init(_pio, _sm, _offset, &_sm_config);
    pio_sm_set_enabled(_pio, _sm, true);
}


void TftPar8If::write_cmd(uint8_t byte)
{
    set_bits(8);
    gpio_put(_dc_pin, dc_command);
    gpio_put(_cs_pin, cs_assert);
    put((uint32_t)byte << 24);
    wait_sm_idle();
    gpio_put(_cs_pin, cs_deassert);
}


void TftPar8If::write_data(uint8_t byte)
{
    set_bits(8);
    gpio_put(_dc_pin, dc_data);
    gpio_put(_cs_pin, cs_assert);
    put((uint32_t)byte << 24);
    wait_sm_idle();
    gpio_put(_cs_pin, cs_deassert);
}


void TftPar8If::write_data16(uint16_t value)
{
    set_bits(16);
    gpio_put(_dc_pin, dc_data);
    gpio_put(_cs_pin, cs_assert);
    put((uint32_t)value << 16);
    wait_sm_idle();
    gpio_put(_cs_pin, cs_deassert);
}


void TftPar8If::write_data16_blocking(const uint16_t *buf, int count)
{
    set_bits(16);
    gpio_put(_dc_pin, dc_data);
    gpio_put(_cs_pin, cs_assert);
    for (int i = 0; i < count; i++)
        put((uint32_t)buf[i] << 16);
    wait_sm_idle();
    gpio_put(_cs_pin, cs_deassert);
}


void TftPar8If::begin_data16_burst()
{
    // set_bits() waits for the SM to be idle if it has to change anything.
    // If we're already in 16-bit mode there's nothing in flight to wait for
    // (callers wait_transport_idle() between transfers), so D/CX can change.
    set_bits(16);
    wait_sm_idle();
    gpio_put(_dc_pin, dc_data);
    gpio_put(_cs_pin, cs_assert);
}


void TftPar8If::wait_transport_idle()
{
    wait_sm_idle();
    gpio_put(_cs_pin, cs_deassert);
}
