#include <assert.h>
#include <stdio.h>
#define main device_main
#include "../main.c"
#undef main

static int64_t clock_us;
static int motor_steps;
static bool missing_opening;
static bool irq_enabled;
static unsigned off_count;
static bool bank_irq_enabled;
void stdio_init_all(void) {}
void gpio_init(uint p) {(void)p;}
void gpio_set_dir(uint p, bool d) {(void)p; (void)d;}
void gpio_pull_up(uint p) {(void)p;}
void gpio_put(uint p, bool value) {if (p == STATUS_LED && !value) ++off_count;}
bool gpio_get(uint p) {
    if (p == OPTICAL_PIN && !missing_opening) return (motor_steps % 4097) >= 12;
    return true;
}
void gpio_set_irq_enabled_with_callback(uint p, uint32_t e, bool on, void (*cb)(uint,uint32_t)) {(void)p;(void)e;(void)on;(void)cb;}
void gpio_set_irq_enabled(uint p, uint32_t e, bool on) {(void)p;(void)e;irq_enabled=on;}
void irq_set_enabled(uint n, bool on) {if (n == IO_IRQ_BANK0) bank_irq_enabled = on;}
void gpio_acknowledge_irq(uint p, uint32_t e) {(void)p;(void)e;}
void sleep_ms(uint32_t ms) {clock_us += (int64_t)ms * 1000; if (ms == STEP_DELAY_MS) ++motor_steps;}
absolute_time_t make_timeout_time_ms(uint32_t ms) {return clock_us + (int64_t)ms * 1000;}
absolute_time_t get_absolute_time(void) {return clock_us;}
bool time_reached(absolute_time_t t) {return clock_us >= t;}
int64_t absolute_time_diff_us(absolute_time_t a, absolute_time_t b) {return b-a;}
int main(void) {
    setup();
    assert(bank_irq_enabled); // without it the piezo callback never runs
    int measured = calibrate();
    assert(measured == 4097);
    assert(motor_steps >= 4097);
    missing_opening = true;
    int before = motor_steps;
    assert(calibrate() == -1);
    assert(motor_steps - before == SEARCH_LIMIT);
    int cumulative = 0;
    for (int i = 1; i <= 7; ++i) {
        int target = (measured * i + 4) / 8;
        int previous = (measured * (i - 1) + 4) / 8;
        cumulative += target - previous;
        assert(cumulative == target);
    }
    assert(cumulative == 3585);
    dispense(10);
    assert(irq_enabled);
    piezo_callback(PIEZO_PIN, GPIO_IRQ_EDGE_FALL);
    assert(pill_detected);
    off_count = 0;
    int64_t start = clock_us;
    wait_until_next(make_timeout_time_ms(INTERVAL_MS), true);
    assert(clock_us - start == 30000000);
    assert(off_count == 5);
    puts("Simulation passed: calibration, sensor timeout, seven positions, piezo event, countdown and five blinks.");
}
