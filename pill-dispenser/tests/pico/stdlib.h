#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef unsigned int uint;
typedef int64_t absolute_time_t;
#define GPIO_OUT 1
#define GPIO_IN 0
#define GPIO_IRQ_EDGE_FALL 4
#define IO_IRQ_BANK0 13
void irq_set_enabled(uint, bool);
void stdio_init_all(void);
void gpio_init(uint);
void gpio_set_dir(uint, bool);
void gpio_pull_up(uint);
void gpio_put(uint, bool);
bool gpio_get(uint);
void gpio_set_irq_enabled_with_callback(uint, uint32_t, bool, void (*)(uint, uint32_t));
void gpio_set_irq_enabled(uint, uint32_t, bool);
void gpio_acknowledge_irq(uint, uint32_t);
void sleep_ms(uint32_t);
void sleep_us(uint64_t);
void tight_loop_contents(void);
absolute_time_t delayed_by_us(absolute_time_t, uint64_t);
absolute_time_t make_timeout_time_ms(uint32_t);
absolute_time_t get_absolute_time(void);
bool time_reached(absolute_time_t);
int64_t absolute_time_diff_us(absolute_time_t, absolute_time_t);
