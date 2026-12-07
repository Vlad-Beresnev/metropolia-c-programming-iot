#include <assert.h>
#include <stdio.h>
#include <string.h>
#define main device_main
#include "../main.c"
#undef main

#define REVOLUTION 4097
#define OPENING_WIDTH 304  // as measured on the real wheel
#define PLAY 20            // gearbox play in motor steps

static int64_t clock_us;
static int min_position, max_position;
static int motor_steps;      // every step, either direction
static int position;         // wheel position in steps, signed
static int motor;            // motor shaft position; the wheel lags by up to PLAY
static unsigned last_phase;
static bool missing_opening;
static bool irq_enabled;
static unsigned off_count;
static bool bank_irq_enabled;
static uint8_t eeprom[32768];
static uint16_t eeprom_pointer;
static bool eeprom_missing;
static unsigned eeprom_write_attempts;
static unsigned music_coil_writes;
static bool coil_state[4];
static bool trace_music;
static int64_t music_steps_at[20];
static unsigned music_steps_recorded;

void stdio_init_all(void) {}
void gpio_init(uint p) {(void)p;}
void gpio_set_dir(uint p, bool d) {(void)p; (void)d;}
void gpio_pull_up(uint p) {(void)p;}
void gpio_set_function(uint p, uint f) {(void)p; (void)f;}
uint i2c_init(i2c_inst_t *i, uint baud) {(void)i; return baud;}
void gpio_put(uint p, bool value) {
    if (p == STATUS_LED && !value) ++off_count;
    for (unsigned i = 0; i < 4; ++i) if (p == motor_pins[i]) {
        if (trace_music && i == 0 && music_steps_recorded < 20)
            music_steps_at[music_steps_recorded++] = clock_us;
        coil_state[i] = value;
        ++music_coil_writes;
    }
}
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
    if (!nostop) ++eeprom_write_attempts;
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
        motor += phase == (last_phase + 1) % 8 ? 1 : -1;
        last_phase = phase;
        if (motor > position + PLAY) position = motor - PLAY;  // pushing forward
        if (motor < position) position = motor;                // pushing backward
        if (position < min_position) min_position = position;
        if (position > max_position) max_position = position;
    }
}
absolute_time_t make_timeout_time_ms(uint32_t ms) {return clock_us + (int64_t)ms * 1000;}
void sleep_us(uint64_t us) {clock_us += (int64_t)us;}
void tight_loop_contents(void) {++clock_us;}
absolute_time_t delayed_by_us(absolute_time_t t, uint64_t us) {return t + (int64_t)us;}
absolute_time_t get_absolute_time(void) {return clock_us;}
bool time_reached(absolute_time_t t) {return clock_us >= t;}
int64_t absolute_time_diff_us(absolute_time_t a, absolute_time_t b) {return b-a;}

// Puts the wheel at p with the gears loaded forward, as after any forward move.
static void place(int p) {position = p; motor = p + PLAY;}

// Interrupted turn: restart somewhere inside the move toward dose doses_done + 1.
static void check_recovery(int doses_done, int partial_steps) {
    int calibrated = REVOLUTION + CALIBRATION_OFFSET_STEPS;  // where calibrate() left the wheel
    int start = calibrated + position_of(REVOLUTION, doses_done) + partial_steps;
    place(start);
    min_position = max_position = position;
    dispenser_state state = {.doses_done = (uint8_t)doses_done, .turning = 1,
                             .steps_per_revolution = REVOLUTION,
                             .opening_width = OPENING_WIDTH};
    assert(recover_position(&state));
    assert(position == calibrated + position_of(REVOLUTION, doses_done));
    assert(motor == position + PLAY);  // gears loaded forward, like after calibration
    // Never closer to compartment 7 than BACKLASH_MARGIN behind the calibration stop.
    assert(min_position >= calibrated - BACKLASH_MARGIN);
    if (doses_done > 0) {
        assert(max_position <= start);  // never forward over the full compartments
    } else {
        // Before dose 1 only compartment 1, the dose being given, comes close.
        assert(max_position <= REVOLUTION + OPENING_WIDTH || max_position == start);
    }
}

int main(void) {
    setup();
    assert(bank_irq_enabled); // without it the piezo callback never runs

    // Only the two lowest Fur Elise pitches move up an octave; rests,
    // other pitches, and the complete Turkish March remain unchanged.
    for (unsigned i = 0; i < sizeof elise_notes / sizeof *elise_notes; ++i) {
        unsigned delay = elise_notes[i].delay_us;
        unsigned expected = delay == ELISE_SECOND_LOWEST_DELAY_US || delay == ELISE_LOWEST_DELAY_US
                            ? (delay + 1) / 2 : delay;
        assert(music_delay(0, delay) == expected);
    }
    for (unsigned i = 0; i < sizeof mozart_notes / sizeof *mozart_notes; ++i)
        assert(music_delay(1, mozart_notes[i].delay_us) == mozart_notes[i].delay_us);

    // Calibration
    place(100);
    int measured = calibrate();
    assert(measured == REVOLUTION);
    assert(opening_width == OPENING_WIDTH);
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
    unsigned saved_phase = phase;
    music_coil_writes = 0;
    trace_music = true;
    music_steps_recorded = 0;
    wait_until_next(make_timeout_time_ms(INTERVAL_MS), true, 0);
    trace_music = false;
    assert(music_steps_recorded == 20);
    for (unsigned i = 1; i < 20; ++i) assert(music_steps_at[i] - music_steps_at[i - 1] == elise_notes[0].delay_us);
    assert(clock_us - start == 30000000);
    assert(off_count == 5);
    assert(phase == saved_phase);
    assert(music_coil_writes > 100);
    for (unsigned i = 0; i < 4; ++i) assert(!coil_state[i]);
    start = clock_us;
    music_coil_writes = 0;
    wait_until_next(make_timeout_time_ms(INTERVAL_MS), false, 1);
    assert(clock_us - start == 30000000 && phase == saved_phase);
    assert(music_coil_writes > 100);
    for (unsigned i = 0; i < 4; ++i) assert(!coil_state[i]);

    // EEPROM: blank memory is not a state, a saved state reads back, damage is caught
    dispenser_state state;
    memset(eeprom, 0xff, sizeof eeprom);
    assert(!load_state(&state));
    state = (dispenser_state){.doses_done = 3, .turning = 1, .results = 0x05,
                              .steps_per_revolution = REVOLUTION,
                              .opening_width = OPENING_WIDTH};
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
    // A failed write is retried, then reported as not saved
    eeprom_write_attempts = 0;
    assert(!save_state(&state));
    assert(eeprom_write_attempts == SAVE_ATTEMPTS);
    eeprom_missing = false;

    // Recovery returns to the exact position and never passes full compartments
    check_recovery(0, OPENING_WIDTH - CALIBRATION_OFFSET_STEPS - 1);  // first dose, still in the opening
    check_recovery(0, OPENING_WIDTH - CALIBRATION_OFFSET_STEPS);      // first dose, just out of it
    for (int done = 0; done < PILL_COUNT; ++done) {
        check_recovery(done, 0);                                   // stopped normally
        check_recovery(done, 1);                                   // cut off at once
        check_recovery(done, position_of(REVOLUTION, 1) / 2);      // cut off half way
        check_recovery(done, position_of(REVOLUTION, 1) - 1);      // cut off at the end
    }
    // Without a visible opening, recovery gives up after a bounded move
    missing_opening = true;
    int start_position = REVOLUTION + CALIBRATION_OFFSET_STEPS + position_of(REVOLUTION, 3) + 200;
    place(start_position);
    min_position = position;
    dispenser_state lost = {.doses_done = 3, .turning = 1, .steps_per_revolution = REVOLUTION,
                            .opening_width = OPENING_WIDTH};
    assert(!recover_position(&lost));
    // A broken sensor gives no position, so the only promise is a bounded move.
    int limit = CALIBRATION_OFFSET_STEPS + position_of(REVOLUTION, 4) - OPENING_WIDTH + BACKLASH_MARGIN;
    assert(start_position - min_position <= limit);
    missing_opening = false;

    // The record keeps the coil pattern the motor stopped on
    phase = 5;
    save_state(&state);
    assert(load_state(&loaded) && loaded.phase == 5);
    // A width that does not fit in a compartment is rejected
    state.opening_width = REVOLUTION / COMPARTMENTS;
    save_state(&state);
    assert(!load_state(&loaded));
    phase = last_phase;

    // A full cycle writes the state: turning is set only while the motor moves
    place(REVOLUTION + CALIBRATION_OFFSET_STEPS);
    state = (dispenser_state){.steps_per_revolution = REVOLUTION, .opening_width = OPENING_WIDTH};
    save_state(&state);
    run_doses(&state, false);
    assert(load_state(&loaded));
    assert(loaded.doses_done == PILL_COUNT && loaded.turning == 0);
    assert(position == REVOLUTION + CALIBRATION_OFFSET_STEPS + position_of(REVOLUTION, 7));

    // A broken EEPROM does not stop the last dose from being given on time
    place(REVOLUTION + CALIBRATION_OFFSET_STEPS + position_of(REVOLUTION, 6));
    state.doses_done = 6;
    eeprom_missing = true;
    run_doses(&state, false);
    eeprom_missing = false;
    assert(state.doses_done == PILL_COUNT);
    assert(position == REVOLUTION + CALIBRATION_OFFSET_STEPS + position_of(REVOLUTION, 7));

    puts("Simulation passed: calibration, seven positions, piezo, countdown, EEPROM state, recovery.");
}
