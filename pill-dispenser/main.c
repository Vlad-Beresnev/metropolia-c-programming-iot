#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"

#define OPTICAL_PIN 28
#define PIEZO_PIN 27
#define CALIBRATE_BUTTON 9  // SW0
#define START_BUTTON 8      // SW1
#define STATUS_LED 20
#define STEP_DELAY_MS 3
#define SEARCH_LIMIT 10000
// Steps from the opening edge to the drop-tube alignment; tuned on hardware.
#define CALIBRATION_OFFSET_STEPS 128
// Extra steps allowed for gearbox play when the motor changes direction.
#define BACKLASH_MARGIN 64
#define COMPARTMENTS 8
#define PILL_COUNT 7
#define INTERVAL_MS 30000
#define FALL_WAIT_MS 1000

#define I2C_PORT i2c0
#define I2C_SDA_PIN 16
#define I2C_SCL_PIN 17
#define I2C_BAUD 100000
#define EEPROM_ADDRESS 0x50
#define EEPROM_TIMEOUT_US 50000
#define EEPROM_WRITE_DELAY_MS 10
#define STATE_ADDRESS 0x0000  // start of a 64-byte page, so one write never wraps
#define STATE_MAGIC 0xD5
#define MIN_STEPS_PER_REVOLUTION 3000
#define MAX_STEPS_PER_REVOLUTION 5000

typedef struct {
    uint8_t magic;
    uint8_t doses_done;  // 0..PILL_COUNT
    uint8_t turning;     // 1 from just before the motor starts until it stops
    uint8_t results;     // bit n set: a pill was detected at dose n + 1
    uint16_t steps_per_revolution;
    uint16_t crc;
} dispenser_state;

static const uint motor_pins[] = {2, 3, 6, 13};
static const bool phases[8][4] = {
    {1,0,0,0}, {1,1,0,0}, {0,1,0,0}, {0,1,1,0},
    {0,0,1,0}, {0,0,1,1}, {0,0,0,1}, {1,0,0,1}
};
static unsigned phase;
static volatile bool pill_detected;

static void piezo_callback(uint gpio, uint32_t events) {
    if (gpio == PIEZO_PIN && (events & GPIO_IRQ_EDGE_FALL)) pill_detected = true;
}

// Status changes go through here; LoRa sending will be added in this function.
static void report(const char *format, ...) {
    char message[64];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof message, format, args);
    va_end(args);
    printf("STATUS: %s\n", message);
}

static bool eeprom_write(uint16_t address, const uint8_t *data, size_t length) {
    uint8_t buffer[2 + sizeof(dispenser_state)];
    if (length > sizeof buffer - 2) return false;
    buffer[0] = (uint8_t)(address >> 8);
    buffer[1] = (uint8_t)address;
    memcpy(buffer + 2, data, length);
    int written = i2c_write_timeout_us(I2C_PORT, EEPROM_ADDRESS, buffer, length + 2, false,
                                       EEPROM_TIMEOUT_US);
    sleep_ms(EEPROM_WRITE_DELAY_MS);  // the EEPROM ignores I2C until its write cycle ends
    return written == (int)(length + 2);
}

static bool eeprom_read(uint16_t address, uint8_t *data, size_t length) {
    uint8_t location[2] = {(uint8_t)(address >> 8), (uint8_t)address};
    int written = i2c_write_timeout_us(I2C_PORT, EEPROM_ADDRESS, location, sizeof location, true,
                                       EEPROM_TIMEOUT_US);
    if (written != (int)sizeof location) return false;
    int read = i2c_read_timeout_us(I2C_PORT, EEPROM_ADDRESS, data, length, false,
                                   EEPROM_TIMEOUT_US);
    return read == (int)length;
}

static uint16_t crc16(const uint8_t *data, size_t length) {
    uint16_t crc = 0xffff;
    while (length > 0) {
        uint8_t x = (uint8_t)(crc >> 8) ^ *data;
        x ^= x >> 4;
        crc = (uint16_t)((crc << 8) ^ ((uint16_t)x << 12) ^ ((uint16_t)x << 5) ^ x);
        data++;
        length--;
    }
    return crc;
}

static uint16_t state_crc(const dispenser_state *state) {
    return crc16((const uint8_t *)state, offsetof(dispenser_state, crc));
}

static void save_state(dispenser_state *state) {
    state->magic = STATE_MAGIC;
    state->crc = state_crc(state);
    if (!eeprom_write(STATE_ADDRESS, (const uint8_t *)state, sizeof *state)) {
        puts("EEPROM write failed; state is not saved");
    }
}

// A new calibration makes the stored position meaningless, so drop it first.
static void forget_state(void) {
    const uint8_t blank = 0;
    if (!eeprom_write(STATE_ADDRESS, &blank, 1)) puts("EEPROM write failed");
}

static bool load_state(dispenser_state *state) {
    if (!eeprom_read(STATE_ADDRESS, (uint8_t *)state, sizeof *state)) {
        puts("EEPROM read failed; starting without saved state");
        return false;
    }
    return state->magic == STATE_MAGIC
        && state->crc == state_crc(state)
        && state->doses_done <= PILL_COUNT
        && state->turning <= 1
        && state->steps_per_revolution >= MIN_STEPS_PER_REVOLUTION
        && state->steps_per_revolution <= MAX_STEPS_PER_REVOLUTION;
}

static void motor_off(void) {
    for (unsigned i = 0; i < 4; ++i) gpio_put(motor_pins[i], false);
}

static void apply_phase(void) {
    for (unsigned i = 0; i < 4; ++i) gpio_put(motor_pins[i], phases[phase][i]);
    sleep_ms(STEP_DELAY_MS);
}

static void step(void) {
    phase = (phase + 1) % 8;
    apply_phase();
}

static void step_back(void) {
    phase = (phase + 7) % 8;
    apply_phase();
}

static void setup(void) {
    stdio_init_all();
    for (unsigned i = 0; i < 4; ++i) {
        gpio_init(motor_pins[i]);
        gpio_set_dir(motor_pins[i], GPIO_OUT);
    }
    const uint inputs[] = {OPTICAL_PIN, PIEZO_PIN, CALIBRATE_BUTTON, START_BUTTON};
    for (unsigned i = 0; i < 4; ++i) {
        gpio_init(inputs[i]);
        gpio_set_dir(inputs[i], GPIO_IN);
        gpio_pull_up(inputs[i]);
    }
    gpio_init(STATUS_LED);
    gpio_set_dir(STATUS_LED, GPIO_OUT);
    gpio_set_irq_enabled_with_callback(PIEZO_PIN, GPIO_IRQ_EDGE_FALL, false, &piezo_callback);
    // Disabled registration does not enable the bank IRQ; dispense() gates the pin.
    irq_set_enabled(IO_IRQ_BANK0, true);

    i2c_init(I2C_PORT, I2C_BAUD);
    gpio_set_function(I2C_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_SDA_PIN);
    gpio_pull_up(I2C_SCL_PIN);
}

static void wait_for_press(uint pin, bool blink) {
    bool led = true;
    while (!gpio_get(pin)) sleep_ms(10); // Require a fresh press.
    gpio_put(STATUS_LED, led);
    absolute_time_t next_blink = make_timeout_time_ms(500);
    while (true) {
        if (!gpio_get(pin)) {
            sleep_ms(30);
            if (!gpio_get(pin)) {
                while (!gpio_get(pin)) sleep_ms(10);
                sleep_ms(30);
                return;
            }
        }
        if (blink && time_reached(next_blink)) {
            led = !led;
            gpio_put(STATUS_LED, led);
            next_blink = make_timeout_time_ms(500);
        }
        sleep_ms(10);
    }
}

// A fresh high-to-low transition identifies the opening even if we start inside it.
static int find_opening(bool *was_high, int limit) {
    for (int count = 1; count <= limit; ++count) {
        step();
        bool high = gpio_get(OPTICAL_PIN);
        bool found = *was_high && !high;
        *was_high = high;
        if (found) return count;
    }
    return -1;
}

static int calibrate(void) {
    bool high = gpio_get(OPTICAL_PIN);
    if (find_opening(&high, SEARCH_LIMIT) < 0) return -1;
    // The second edge guarantees at least one full revolution and measures it.
    int steps_per_revolution = find_opening(&high, SEARCH_LIMIT);
    if (steps_per_revolution < 0) return -1;
    // The edge is where the opening starts, not where the compartment meets the drop tube.
    for (int i = 0; i < CALIBRATION_OFFSET_STEPS; ++i) step();
    return steps_per_revolution;
}

// Steps from the calibration position to compartment `pill`, rounded per position
// so that the seven moves add up without drift.
static int position_of(int steps_per_revolution, int pill) {
    return (steps_per_revolution * pill + COMPARTMENTS / 2) / COMPARTMENTS;
}

// After a restart the wheel is somewhere between compartment doses_done and the
// next one. Turning backward passes only compartments that are already empty.
// Then it approaches the opening edge forward, exactly like calibrate(), so the
// same offset and the same gearbox play apply.
static bool recover_position(int steps_per_revolution, int doses_done) {
    int limit = position_of(steps_per_revolution, doses_done + 1)
              + CALIBRATION_OFFSET_STEPS + BACKLASH_MARGIN;
    int moved = 0;
    while (gpio_get(OPTICAL_PIN)) {   // back into the opening
        if (moved++ >= limit) return false;
        step_back();
    }
    while (!gpio_get(OPTICAL_PIN)) {  // back just past its start edge
        if (moved++ >= limit) return false;
        step_back();
    }
    bool high = true;
    if (find_opening(&high, 2 * BACKLASH_MARGIN) < 0) return false;
    for (int i = 0; i < CALIBRATION_OFFSET_STEPS; ++i) step();
    for (int i = 0; i < position_of(steps_per_revolution, doses_done); ++i) step();
    return true;
}

static void wait_until_next(absolute_time_t deadline, bool missed) {
    unsigned blink_changes = 0;
    bool led = true;
    absolute_time_t next_blink = get_absolute_time();
    int last_seconds = -1;
    while (!time_reached(deadline)) {
        if (missed && blink_changes < 10 && time_reached(next_blink)) {
            led = !led;
            gpio_put(STATUS_LED, led);
            ++blink_changes;
            next_blink = make_timeout_time_ms(200);
        }
        int64_t remaining = absolute_time_diff_us(get_absolute_time(), deadline);
        int seconds = (int)((remaining + 999999) / 1000000);
        if (seconds != last_seconds) {
            printf("\rNext pill in %2d seconds   ", seconds);
            fflush(stdout);
            last_seconds = seconds;
        }
        sleep_ms(10);
    }
    gpio_put(STATUS_LED, true);
    puts("\rNext pill in  0 seconds   ");
}

static void dispense(int steps) {
    pill_detected = false;
    gpio_acknowledge_irq(PIEZO_PIN, GPIO_IRQ_EDGE_FALL);
    gpio_set_irq_enabled(PIEZO_PIN, GPIO_IRQ_EDGE_FALL, true);
    for (int i = 0; i < steps; ++i) step();
    motor_off();
}

// wait_first is false when the first dose is due now: after SW1, or when the
// previous run was cut off in the middle of this dose.
static void run_doses(dispenser_state *state, bool wait_first) {
    bool missed = false;
    absolute_time_t deadline = make_timeout_time_ms(INTERVAL_MS);
    while (state->doses_done < PILL_COUNT) {
        if (wait_first) wait_until_next(deadline, missed);
        wait_first = true;
        int pill = state->doses_done + 1;
        printf("Dispensing %d of %d\n", pill, PILL_COUNT);

        state->turning = 1;
        save_state(state);  // must be stored before the motor moves
        dispense(position_of(state->steps_per_revolution, pill)
               - position_of(state->steps_per_revolution, pill - 1));
        deadline = make_timeout_time_ms(INTERVAL_MS);
        // Cleared as soon as the wheel stops: a restart during the fall wait
        // must not give this dose again.
        state->doses_done = (uint8_t)pill;
        state->turning = 0;
        save_state(state);

        sleep_ms(FALL_WAIT_MS);
        gpio_set_irq_enabled(PIEZO_PIN, GPIO_IRQ_EDGE_FALL, false);
        missed = !pill_detected;
        if (!missed) {
            state->results |= (uint8_t)(1u << (pill - 1));
            save_state(state);
        }
        report(missed ? "NO PILL %d" : "PILL %d DISPENSED", pill);
    }
    if (missed) {
        // The last failed dose also receives five blinks.
        for (int i = 0; i < 5; ++i) {
            gpio_put(STATUS_LED, false); sleep_ms(200);
            gpio_put(STATUS_LED, true); sleep_ms(200);
        }
    }
    report("EMPTY");
}

int main(void) {
    setup();
    puts("Pill dispenser");
    report("BOOT");
    dispenser_state state;
    bool resume = false;
    if (load_state(&state)) {
        if (state.turning) report("POWER OFF DURING TURN %d", state.doses_done + 1);
        resume = state.doses_done < PILL_COUNT;
    }
    while (true) {
        bool wait_first = false;
        if (resume) {
            resume = false;
            printf("Restoring: %d of %d doses done. Turning back to the opening.\n",
                   state.doses_done, PILL_COUNT);
            bool found = recover_position(state.steps_per_revolution, state.doses_done);
            motor_off();
            if (!found) {
                report("RECOVERY FAILED");
                puts("Calibration turns the wheel a full turn: empty the wheel first.");
                continue;
            }
            bool interrupted = state.turning;
            state.turning = 0;
            save_state(&state);
            report("RECOVERED %d OF %d", state.doses_done, PILL_COUNT);
            if (state.doses_done == 0 && !interrupted) {
                puts("Press SW1 to start.");
                wait_for_press(START_BUTTON, false);
            } else {
                wait_first = !interrupted;
            }
        } else {
            puts("Waiting for calibration: press SW0");
            wait_for_press(CALIBRATE_BUTTON, true);
            gpio_put(STATUS_LED, true);
            forget_state();
            puts("Calibrating: the wheel will turn at least one full revolution");
            int steps_per_revolution = calibrate();
            motor_off();
            if (steps_per_revolution < 0) {
                puts("Calibration failed: optical opening not found. Check sensor, then press SW0 to retry.");
                continue;
            }
            state = (dispenser_state){.steps_per_revolution = (uint16_t)steps_per_revolution};
            save_state(&state);
            report("CALIBRATED %d", steps_per_revolution);
            puts("Press SW1 to start.");
            wait_for_press(START_BUTTON, false);
        }
        run_doses(&state, wait_first);
    }
}
