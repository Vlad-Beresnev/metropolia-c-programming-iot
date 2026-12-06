#pragma once
#include <stddef.h>
#include "pico/stdlib.h"
typedef struct i2c_inst i2c_inst_t;
#define i2c0 ((i2c_inst_t *)0)
#define GPIO_FUNC_I2C 3
uint i2c_init(i2c_inst_t *, uint);
void gpio_set_function(uint, uint);
int i2c_write_timeout_us(i2c_inst_t *, uint8_t, const uint8_t *, size_t, bool, uint);
int i2c_read_timeout_us(i2c_inst_t *, uint8_t, uint8_t *, size_t, bool, uint);
