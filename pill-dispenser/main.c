#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "pico/stdlib.h"

#define OPTICAL_PIN 28
#define PIEZO_PIN 27
#define CALIBRATE_BUTTON 9  // SW0
#define START_BUTTON 8      // SW1
#define STATUS_LED 20
#define STEP_DELAY_MS 3
#define SEARCH_LIMIT 10000
// Steps from the opening edge to the drop-tube alignment; tuned on hardware.
#define CALIBRATION_OFFSET_STEPS 128
#define COMPARTMENTS 8
#define PILL_COUNT 7
#define INTERVAL_MS 30000
#define FALL_WAIT_MS 1000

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

static void motor_off(void) {
    for (unsigned i = 0; i < 4; ++i) gpio_put(motor_pins[i], false);
}

static void step(void) {
    phase = (phase + 1) % 8;
    for (unsigned i = 0; i < 4; ++i) gpio_put(motor_pins[i], phases[phase][i]);
    sleep_ms(STEP_DELAY_MS);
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
static int find_opening(bool *was_high) {
    for (int count = 1; count <= SEARCH_LIMIT; ++count) {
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
    if (find_opening(&high) < 0) return -1;
    // The second edge guarantees at least one full revolution and measures it.
    int steps_per_revolution = find_opening(&high);
    if (steps_per_revolution < 0) return -1;
    // The edge is where the opening starts, not where the compartment meets the drop tube.
    for (int i = 0; i < CALIBRATION_OFFSET_STEPS; ++i) step();
    return steps_per_revolution;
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

int main(void) {
    setup();
    puts("Pill dispenser: fundamental version");
    while (true) {
        puts("Waiting for calibration: press SW0");
        wait_for_press(CALIBRATE_BUTTON, true);
        gpio_put(STATUS_LED, true);
        puts("Calibrating: the wheel will turn at least one full revolution");
        int steps_per_revolution = calibrate();
        motor_off();
        if (steps_per_revolution < 0) {
            puts("Calibration failed: optical opening not found. Check sensor, then press SW0 to retry.");
            continue;
        }
        printf("Calibrated: %d steps per revolution. Press SW1 to start.\n", steps_per_revolution);
        wait_for_press(START_BUTTON, false);
        for (int pill = 1; pill <= PILL_COUNT; ++pill) {
            // Difference between cumulative rounded positions prevents rounding drift.
            int target = (steps_per_revolution * pill + COMPARTMENTS / 2) / COMPARTMENTS;
            int previous = (steps_per_revolution * (pill - 1) + COMPARTMENTS / 2) / COMPARTMENTS;
            printf("Dispensing %d of %d\n", pill, PILL_COUNT);
            dispense(target - previous);
            absolute_time_t deadline = make_timeout_time_ms(INTERVAL_MS);
            sleep_ms(FALL_WAIT_MS);
            gpio_set_irq_enabled(PIEZO_PIN, GPIO_IRQ_EDGE_FALL, false);
            bool detected = pill_detected;
            puts(detected ? "Pill detected" : "No pill detected");
            if (pill < PILL_COUNT) {
                wait_until_next(deadline, !detected);
            } else if (!detected) {
                // The last failed dose also receives five blinks.
                for (int i = 0; i < 5; ++i) {
                    gpio_put(STATUS_LED, false); sleep_ms(200);
                    gpio_put(STATUS_LED, true); sleep_ms(200);
                }
            }
        }
        puts("Seven dispensing movements complete.");
    }
}
