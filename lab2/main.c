#include "pico/stdlib.h"
#include "pico/util/queue.h"
#include "hardware/gpio.h"
#include "hardware/pwm.h"


// Course-board GPIO mapping.
#define LED_1_PIN 20
#define LED_2_PIN 21
#define LED_3_PIN 22

#define ROT_A_PIN 10
#define ROT_B_PIN 11
#define ROT_SWITCH_PIN 12

#define PWM_DIVIDER 125.0f       // 125 MHz / 125 = 1 MHz PWM clock.
#define PWM_WRAP 999             // 1000 PWM counts per period = 1 kHz.
#define ENCODER_QUEUE_SIZE 32    // Buffered ISR-to-main events.
#define DEBOUNCE_SAMPLES 3
#define DEBOUNCE_DELAY_MS 10

static bool leds_on = true;      // Logical LED state.
static uint brightness = 50;     // Saved brightness in percent, 0..100.
static bool button_locked = false;
static queue_t encoder_events;   // Queue avoids sharing a mutable counter with the ISR.

static void init_pwm_slice(uint gpio) {
    // PWM settings belong to a slice; GPIO 20/21 share one slice, GPIO 22 uses another.
    uint slice_num = pwm_gpio_to_slice_num(gpio);
    pwm_config config = pwm_get_default_config();

    pwm_config_set_clkdiv(&config, PWM_DIVIDER);
    pwm_config_set_wrap(&config, PWM_WRAP);
    pwm_init(slice_num, &config, true);
}

static void set_brightness(uint percent) {
    // PWM compare level: 0% -> 0, 50% -> 500, 100% -> 1000.
    uint level = percent * (PWM_WRAP + 1) / 100;

    pwm_set_gpio_level(LED_1_PIN, level);
    pwm_set_gpio_level(LED_2_PIN, level);
    pwm_set_gpio_level(LED_3_PIN, level);
}

static void encoder_callback(uint gpio, uint32_t events) {
    if (gpio == ROT_A_PIN && (events & GPIO_IRQ_EDGE_RISE)) {
        int direction = gpio_get(ROT_B_PIN) ? -1 : 1;
        // ISR only records the event. Main-loop code changes brightness and LEDs.
        queue_try_add(&encoder_events, &direction);
    }
}

static bool button_is_pressed(void) {
    int pressed_samples = 0;
    int released_samples = 0;

    // Accept a state only after three consecutive readings to filter contact bounce.
    while (pressed_samples < DEBOUNCE_SAMPLES &&
           released_samples < DEBOUNCE_SAMPLES) {
        if (!gpio_get(ROT_SWITCH_PIN)) {
            pressed_samples++;
            released_samples = 0;
        } else {
            released_samples++;
            pressed_samples = 0;
        }

        sleep_ms(DEBOUNCE_DELAY_MS);
    }

    return pressed_samples > released_samples;
}

static void handle_button(void) {
    bool pressed = button_is_pressed();

    if (pressed && !button_locked) {
        button_locked = true;

        // At invisible 0% brightness, restore a visible value instead of switching off.
        if (leds_on && brightness == 0) {
            brightness = 50;
            set_brightness(brightness);
        } else {
            leds_on = !leds_on;

            if (leds_on) {
                set_brightness(brightness);
            } else {
                set_brightness(0);
            }
        }
    }

    if (!pressed) {
        button_locked = false;
    }
}

static void handle_encoder(void) {
    int step;

    // Process every queued turn in order outside the interrupt handler.
    while (queue_try_remove(&encoder_events, &step)) {
        if (!leds_on) {
            continue;
        }

        int new_brightness = (int)brightness + step;

        if (new_brightness < 0) {
            new_brightness = 0;
        } else if (new_brightness > 100) {
            new_brightness = 100;
        }

        brightness = (uint)new_brightness;
        set_brightness(brightness);
    }
}



int main(void) {
    gpio_set_function(LED_1_PIN, GPIO_FUNC_PWM);
    gpio_set_function(LED_2_PIN, GPIO_FUNC_PWM);
    gpio_set_function(LED_3_PIN, GPIO_FUNC_PWM);

    // GPIO 20 and 21 use the same PWM slice.
    init_pwm_slice(LED_1_PIN);
    init_pwm_slice(LED_3_PIN);

    set_brightness(brightness); // Start with visible 50% brightness.

    gpio_init(ROT_A_PIN);
    gpio_set_dir(ROT_A_PIN, GPIO_IN);

    gpio_init(ROT_B_PIN);
    gpio_set_dir(ROT_B_PIN, GPIO_IN);

    gpio_init(ROT_SWITCH_PIN);
    gpio_set_dir(ROT_SWITCH_PIN, GPIO_IN);
    gpio_pull_up(ROT_SWITCH_PIN);

    // Initialise the interrupt-safe queue before enabling the GPIO interrupt.
    if (!queue_init(&encoder_events, sizeof(int), ENCODER_QUEUE_SIZE)) {
        while (true) {
            tight_loop_contents();
        }
    }

    gpio_set_irq_enabled_with_callback(
        ROT_A_PIN,
        GPIO_IRQ_EDGE_RISE,
        true,
        &encoder_callback
    );

    // Firmware control loop: debounce button input and consume encoder events.
    while (true) {
        handle_button();
        handle_encoder();
        sleep_ms(1);
    }
}
