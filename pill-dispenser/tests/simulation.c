#include <assert.h>
#include <stdio.h>
#include <string.h>
#define main device_main
#include "../main.c"
#undef main

#define REVOLUTION 4097
#define OPENING_WIDTH 60

static int64_t clock_us;
static int min_position, max_position;
static int motor_steps;      // every step, either direction
static int position;         // wheel position in steps, signed
static unsigned last_phase;
static bool missing_opening;
static bool irq_enabled;
static unsigned off_count;
static bool bank_irq_enabled;
static uint8_t eeprom[32768];
static uint16_t eeprom_pointer;
static bool eeprom_missing;

void stdio_init_all(void) {}
void gpio_init(uint p) {(void)p;}
void gpio_set_dir(uint p, bool d) {(void)p; (void)d;}
void gpio_pull_up(uint p) {(void)p;}
void gpio_set_function(uint p, uint f) {(void)p; (void)f;}
uint i2c_init(i2c_inst_t *i, uint baud) {(void)i; return baud;}
void gpio_put(uint p, bool value) {if (p == STATUS_LED && !value) ++off_count;}
// The opening covers OPENING_WIDTH steps starting at position 0 of every turn.
bool gpio_get(uint p) {
    if (p == OPTICAL_PIN && !missing_opening) {
        int in_turn = ((position % REVOLUTION) + REVOLUTION) % REVOLUTION;
        return in_turn >= OPENING_WIDTH;
    }
    return true;
}
void gpio_set_irq_enabled_with_callback(uint p, uint32_t e, bool on, void (*cb)(uint,uint32_t)) {(void)p;(void)e;(void)on;(void)cb;}
void gpio_set_irq_enabled(uint p, uint32_t e, bool on) {(void)p;(void)e;irq_enabled=on;}
void irq_set_enabled(uint n, bool on) {if (n == IO_IRQ_BANK0) bank_irq_enabled = on;}
void gpio_acknowledge_irq(uint p, uint32_t e) {(void)p;(void)e;}
int i2c_write_timeout_us(i2c_inst_t *i, uint8_t a, const uint8_t *src, size_t len, bool nostop, uint t) {
    (void)i; (void)a; (void)t;
    if (eeprom_missing) return -1;
    eeprom_pointer = (uint16_t)(src[0] << 8 | src[1]);
    if (!nostop) memcpy(eeprom + eeprom_pointer, src + 2, len - 2);
    return (int)len;
}
int i2c_read_timeout_us(i2c_inst_t *i, uint8_t a, uint8_t *dst, size_t len, bool nostop, uint t) {
    (void)i; (void)a; (void)nostop; (void)t;
    if (eeprom_missing) return -1;
    memcpy(dst, eeprom + eeprom_pointer, len);
    return (int)len;
}
void sleep_ms(uint32_t ms) {
    clock_us += (int64_t)ms * 1000;
    if (ms == STEP_DELAY_MS) {
        ++motor_steps;
        position += phase == (last_phase + 1) % 8 ? 1 : -1;
        last_phase = phase;
        if (position < min_position) min_position = position;
        if (position > max_position) max_position = position;
    }
}
absolute_time_t make_timeout_time_ms(uint32_t ms) {return clock_us + (int64_t)ms * 1000;}
absolute_time_t get_absolute_time(void) {return clock_us;}
bool time_reached(absolute_time_t t) {return clock_us >= t;}
int64_t absolute_time_diff_us(absolute_time_t a, absolute_time_t b) {return b-a;}

// Interrupted turn: restart somewhere inside the move toward dose doses_done + 1.
static void check_recovery(int doses_done, int partial_steps) {
    int calibrated = REVOLUTION + CALIBRATION_OFFSET_STEPS;  // where calibrate() left the wheel
    position = calibrated + position_of(REVOLUTION, doses_done) + partial_steps;
    int start = position;
    min_position = max_position = position;
    assert(recover_position(REVOLUTION, doses_done));
    assert(position == calibrated + position_of(REVOLUTION, doses_done));
    // Never forward over the full compartments, never back past the middle of
    // the border to compartment 7 (which is half a compartment behind).
    assert(max_position <= start);
    assert(min_position >= calibrated - position_of(REVOLUTION, 1) / 2);
}

int main(void) {
    setup();
    assert(bank_irq_enabled); // without it the piezo callback never runs

    // Calibration
    position = 100;
    int measured = calibrate();
    assert(measured == REVOLUTION);
    assert(position % REVOLUTION == CALIBRATION_OFFSET_STEPS);
    missing_opening = true;
    int before = motor_steps;
    assert(calibrate() == -1);
    assert(motor_steps - before == SEARCH_LIMIT);
    missing_opening = false;

    // Seven moves add up to seven eighths of a turn without drift
    int cumulative = 0;
    for (int i = 1; i <= 7; ++i) cumulative += position_of(measured, i) - position_of(measured, i - 1);
    assert(cumulative == position_of(measured, 7));

    // Piezo event and countdown
    dispense(10);
    assert(irq_enabled);
    piezo_callback(PIEZO_PIN, GPIO_IRQ_EDGE_FALL);
    assert(pill_detected);
    off_count = 0;
    int64_t start = clock_us;
    wait_until_next(make_timeout_time_ms(INTERVAL_MS), true);
    assert(clock_us - start == 30000000);
    assert(off_count == 5);

    // EEPROM: blank memory is not a state, a saved state reads back, damage is caught
    dispenser_state state;
    memset(eeprom, 0xff, sizeof eeprom);
    assert(!load_state(&state));
    state = (dispenser_state){.doses_done = 3, .turning = 1, .results = 0x05,
                              .steps_per_revolution = REVOLUTION};
    save_state(&state);
    dispenser_state loaded;
    assert(load_state(&loaded));
    assert(loaded.doses_done == 3 && loaded.turning == 1 && loaded.results == 0x05);
    assert(loaded.steps_per_revolution == REVOLUTION);
    eeprom[STATE_ADDRESS + 1] ^= 0x01;  // one flipped bit
    assert(!load_state(&loaded));
    save_state(&state);
    forget_state();
    assert(!load_state(&loaded));
    eeprom_missing = true;
    assert(!load_state(&loaded));
    eeprom_missing = false;

    // Recovery returns to the exact position and never passes full compartments
    for (int done = 0; done < PILL_COUNT; ++done) {
        check_recovery(done, 0);                                   // stopped normally
        check_recovery(done, 1);                                   // cut off at once
        check_recovery(done, position_of(REVOLUTION, 1) / 2);      // cut off half way
        check_recovery(done, position_of(REVOLUTION, 1) - 1);      // cut off at the end
    }
    // Without a visible opening, recovery gives up within the empty compartments
    missing_opening = true;
    position = REVOLUTION + CALIBRATION_OFFSET_STEPS + position_of(REVOLUTION, 3) + 200;
    int start_position = position;
    assert(!recover_position(REVOLUTION, 3));
    int backed = start_position - position;
    assert(backed <= position_of(REVOLUTION, 4) + CALIBRATION_OFFSET_STEPS + BACKLASH_MARGIN);
    missing_opening = false;

    // A full cycle writes the state: turning is set only while the motor moves
    position = REVOLUTION + CALIBRATION_OFFSET_STEPS;
    state = (dispenser_state){.steps_per_revolution = REVOLUTION};
    save_state(&state);
    run_doses(&state, false);
    assert(load_state(&loaded));
    assert(loaded.doses_done == PILL_COUNT && loaded.turning == 0);
    assert(position == REVOLUTION + CALIBRATION_OFFSET_STEPS + position_of(REVOLUTION, 7));

    puts("Simulation passed: calibration, seven positions, piezo, countdown, EEPROM state, recovery.");
}
