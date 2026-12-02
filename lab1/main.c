#include <stdbool.h>
#include <stdint.h>

#include "hardware/pwm.h"
#include "pico/stdlib.h"

// The lab board connects the three buttons to ground when pressed.
// With pull-ups enabled, a pressed button therefore reads as logic zero.
static const uint BUTTON_BRIGHTER = 9; // SW0 (board wires SW_0 to GP9)
static const uint BUTTON_ON_OFF = 8;   // SW1
static const uint BUTTON_DIMMER = 7;   // SW2 (board wires SW_2 to GP7)

// All three LEDs are driven together at the same PWM level.
static const uint led_pins[] = {20, 21, 22};
static const size_t led_count = sizeof(led_pins) / sizeof(led_pins[0]);

// 125 MHz system clock / 125 = 1 MHz PWM input clock.
// A wrap value of 999 makes the PWM period 1000 clock cycles = 1 kHz.
static const uint PWM_CLOCK_DIVIDER = 125;
static const uint16_t PWM_WRAP = 999;
static const uint16_t PWM_FULL_SCALE = PWM_WRAP + 1; // CC = 1000 means 100% duty cycle.

// Five PWM counts every 10 ms gives a smooth full-range fade in about 2 seconds.
static const uint16_t BRIGHTNESS_STEP = 5;
static const uint LOOP_DELAY_MS = 10;
static const uint RELEASE_SAMPLES_REQUIRED = 3;

static bool button_is_pressed(uint pin) {
    // Buttons are active-low because their pull-ups hold them high when released.
    return !gpio_get(pin);
}

static void set_led_level(uint16_t level) {
    // Each GPIO may use a different PWM channel, but receives the same compare value.
    for (size_t i = 0; i < led_count; ++i) {
        const uint pin = led_pins[i];
        pwm_set_chan_level(pwm_gpio_to_slice_num(pin),
                           pwm_gpio_to_channel(pin),
                           level);
    }
}

static void apply_led_state(bool leds_on, uint16_t brightness) {
    // Turning LEDs off changes only the output level; it preserves brightness in memory.
    set_led_level(leds_on ? brightness : 0);
}

static void setup_buttons(void) {
    const uint button_pins[] = {BUTTON_BRIGHTER, BUTTON_ON_OFF, BUTTON_DIMMER};

    // Every course button is wired to ground, so each input needs a pull-up.
    for (size_t i = 0; i < sizeof(button_pins) / sizeof(button_pins[0]); ++i) {
        gpio_init(button_pins[i]);
        gpio_set_dir(button_pins[i], GPIO_IN);
        gpio_pull_up(button_pins[i]);
    }
}

static void setup_pwm(void) {
    // GPIO 20 and 21 share one PWM slice; GPIO 22 uses another.
    // Configure each slice once, then select the PWM function for every LED pin.
    const uint first_slice = pwm_gpio_to_slice_num(led_pins[0]);
    const uint second_slice = pwm_gpio_to_slice_num(led_pins[2]);
    pwm_config config = pwm_get_default_config();

    pwm_config_set_clkdiv_int(&config, PWM_CLOCK_DIVIDER);
    pwm_config_set_wrap(&config, PWM_WRAP);
    pwm_init(first_slice, &config, false);
    pwm_init(second_slice, &config, false);

    for (size_t i = 0; i < led_count; ++i) {
        gpio_set_function(led_pins[i], GPIO_FUNC_PWM);
    }

    set_led_level(0);
    pwm_set_enabled(first_slice, true);
    pwm_set_enabled(second_slice, true);
}

int main(void) {
    bool leds_on = false;       // Logical state, independent of saved brightness.
    bool sw1_locked = false;    // Prevents repeated toggles while SW1 is held.
    uint release_samples = 0;   // Counts stable release samples for SW1.
    uint16_t brightness = PWM_FULL_SCALE / 2; // Begin at visible 50% brightness.

    stdio_init_all();
    setup_buttons();
    setup_pwm();

    // Firmware control loop: poll inputs, update state, then update PWM if needed.
    while (true) {
        if (!sw1_locked && button_is_pressed(BUTTON_ON_OFF)) {
            // At 0% while logically on, SW1 restores visible 50% brightness.
            if (leds_on && brightness == 0) {
                brightness = PWM_FULL_SCALE / 2;
            } else {
                leds_on = !leds_on;
            }

            apply_led_state(leds_on, brightness);
            sw1_locked = true;
            release_samples = 0;
        } else if (sw1_locked) {
            // Require a stable release before SW1 can toggle LEDs again.
            if (button_is_pressed(BUTTON_ON_OFF)) {
                release_samples = 0;
            } else if (++release_samples >= RELEASE_SAMPLES_REQUIRED) {
                sw1_locked = false;
            }
        }

        if (leds_on) {
            const bool brighten_pressed = button_is_pressed(BUTTON_BRIGHTER);
            const bool dim_pressed = button_is_pressed(BUTTON_DIMMER);

            // Simultaneous SW0 and SW2 presses intentionally cancel each other.
            if (brighten_pressed && !dim_pressed && brightness < PWM_FULL_SCALE) {
                const uint16_t remaining = PWM_FULL_SCALE - brightness;
                brightness += remaining < BRIGHTNESS_STEP ? remaining : BRIGHTNESS_STEP;
                apply_led_state(true, brightness);
            } else if (dim_pressed && !brighten_pressed && brightness > 0) {
                brightness -= brightness < BRIGHTNESS_STEP ? brightness : BRIGHTNESS_STEP;
                apply_led_state(true, brightness);
            }
        }

        sleep_ms(LOOP_DELAY_MS);
    }
}
