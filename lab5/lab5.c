#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "hardware/i2c.h"
#include "pico/stdlib.h"

// Check these pins against the course board's EEPROM connector wiring.
#define I2C_PORT i2c0
#define I2C_SDA_PIN 16
#define I2C_SCL_PIN 17
#define EEPROM_DEVICE_ADDRESS 0x50
#define EEPROM_SIZE 32768u
#define EEPROM_PAGE_SIZE 64u
#define EEPROM_TIMEOUT_US 50000u
#define LED_STATE_ADDRESS (EEPROM_SIZE - 2u)
#define LOG_ENTRY_SIZE 64u
#define LOG_ENTRY_COUNT 32u
#define LOG_MAX_TEXT 61u

static const uint led_pins[] = {20, 21, 22};
static const uint button_pins[] = {9, 8, 7};

// Writes must not cross a page boundary: the EEPROM would wrap them.
static bool eeprom_write(uint16_t address, const uint8_t *data, size_t length) {
    if ((size_t)address + length > EEPROM_SIZE) return false;
    while (length > 0) {
        uint8_t buffer[2 + EEPROM_PAGE_SIZE];
        size_t chunk = EEPROM_PAGE_SIZE - (address % EEPROM_PAGE_SIZE);
        if (chunk > length) chunk = length;
        buffer[0] = (uint8_t)(address >> 8);
        buffer[1] = (uint8_t)address;
        memcpy(buffer + 2, data, chunk);
        if (i2c_write_timeout_us(I2C_PORT, EEPROM_DEVICE_ADDRESS, buffer,
                                 chunk + 2, false, EEPROM_TIMEOUT_US) != (int)(chunk + 2)) return false;
        // Allow the internal write cycle to finish before the next transaction.
        sleep_ms(10);
        address += (uint16_t)chunk;
        data += chunk;
        length -= chunk;
    }
    return true;
}

static bool eeprom_read(uint16_t address, uint8_t *data, size_t length) {
    if ((size_t)address + length > EEPROM_SIZE) return false;
    if (length == 0) return true;
    uint8_t location[2] = {(uint8_t)(address >> 8), (uint8_t)address};
    if (i2c_write_timeout_us(I2C_PORT, EEPROM_DEVICE_ADDRESS, location, 2,
                             true, EEPROM_TIMEOUT_US) != 2) return false;
    return i2c_read_timeout_us(I2C_PORT, EEPROM_DEVICE_ADDRESS, data, length,
                               false, EEPROM_TIMEOUT_US) == (int)length;
}

static uint16_t crc16(const uint8_t *data, size_t length) {
    uint16_t crc = 0xffff;
    while (length--) {
        uint8_t x = (uint8_t)(crc >> 8) ^ *data++;
        x ^= x >> 4;
        crc = (uint16_t)((crc << 8) ^ ((uint16_t)x << 12) ^
                         ((uint16_t)x << 5) ^ x);
    }
    return crc;
}

// Return false only on I2C failure; validity is reported separately.
static bool read_log_entry(unsigned index, uint8_t *entry, bool *valid) {
    if (!eeprom_read((uint16_t)(index * LOG_ENTRY_SIZE), entry, LOG_ENTRY_SIZE)) return false;
    *valid = false;
    if (entry[0] == 0) return true;
    for (size_t i = 1; i <= LOG_MAX_TEXT; ++i) {
        if (entry[i] == 0) {
            *valid = crc16(entry, i + 3) == 0;
            break;
        }
    }
    return true;
}

static bool erase_log(void) {
    const uint8_t zero = 0;
    for (unsigned i = 0; i < LOG_ENTRY_COUNT; ++i) {
        if (!eeprom_write((uint16_t)(i * LOG_ENTRY_SIZE), &zero, 1)) return false;
    }
    return true;
}

static bool append_log(const char *message) {
    size_t length = strlen(message);
    if (length == 0 || length > LOG_MAX_TEXT) return false;
    uint8_t entry[LOG_ENTRY_SIZE];
    unsigned index;
    for (index = 0; index < LOG_ENTRY_COUNT; ++index) {
        bool valid;
        if (!read_log_entry(index, entry, &valid)) return false;
        if (!valid) break;
    }
    if (index == LOG_ENTRY_COUNT) {
        if (!erase_log()) return false;
        index = 0;
    }
    memcpy(entry, message, length + 1);
    uint16_t crc = crc16(entry, length + 1);
    entry[length + 1] = (uint8_t)(crc >> 8);
    entry[length + 2] = (uint8_t)crc;
    return eeprom_write((uint16_t)(index * LOG_ENTRY_SIZE), entry, length + 3);
}

static bool print_log(void) {
    uint8_t entry[LOG_ENTRY_SIZE];
    for (unsigned i = 0; i < LOG_ENTRY_COUNT; ++i) {
        bool valid;
        if (!read_log_entry(i, entry, &valid)) return false;
        if (!valid) break;
        printf("%s\n", (char *)entry);
    }
    return true;
}

static void apply_leds(uint8_t state) {
    for (unsigned i = 0; i < 3; ++i) gpio_put(led_pins[i], (state >> i) & 1u);
}

static void report_state(uint8_t state, bool save_log) {
    char message[LOG_ENTRY_SIZE];
    snprintf(message, sizeof(message), "%llu s: LEDs %u %u %u",
             (unsigned long long)(time_us_64() / 1000000u),
             (unsigned)(state & 1u), (unsigned)((state >> 1) & 1u),
             (unsigned)((state >> 2) & 1u));
    puts(message);
    if (save_log && !append_log(message)) puts("EEPROM log write failed");
}

int main(void) {
    stdio_init_all();
    i2c_init(I2C_PORT, 100000);
    gpio_set_function(I2C_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_SDA_PIN);
    gpio_pull_up(I2C_SCL_PIN);
    for (unsigned i = 0; i < 3; ++i) {
        gpio_init(led_pins[i]);
        gpio_set_dir(led_pins[i], GPIO_OUT);
        gpio_init(button_pins[i]);
        gpio_set_dir(button_pins[i], GPIO_IN);
        gpio_pull_up(button_pins[i]);
    }

    uint8_t saved[2];
    uint8_t state = 2; // The middle LED is on if the saved state is invalid.
    if (!eeprom_read(LED_STATE_ADDRESS, saved, sizeof(saved))) {
        puts("EEPROM state read failed; using default");
    } else if ((uint8_t)(saved[0] ^ saved[1]) == 0xff && (saved[0] & ~7u) == 0) {
        state = saved[0];
    }
    apply_leds(state);
    report_state(state, false);
    if (!append_log("Boot")) puts("EEPROM log write failed");
    puts("Commands: read, erase");

    bool stable[3] = {false, false, false};
    bool previous[3] = {false, false, false};
    uint64_t changed_at[3] = {0, 0, 0};
    char command[16];
    size_t command_length = 0;
    bool command_overflow = false;
    while (true) {
        uint64_t now = time_us_64();
        for (unsigned i = 0; i < 3; ++i) {
            bool pressed = !gpio_get(button_pins[i]);
            if (pressed != previous[i]) {
                previous[i] = pressed;
                changed_at[i] = now;
            }
            if (pressed != stable[i] && now - changed_at[i] >= 30000) {
                stable[i] = pressed;
                if (pressed) {
                    state ^= (uint8_t)(1u << i);
                    apply_leds(state);
                    saved[0] = state;
                    saved[1] = (uint8_t)~state;
                    if (!eeprom_write(LED_STATE_ADDRESS, saved, sizeof(saved)))
                        puts("EEPROM state write failed");
                    report_state(state, true);
                }
            }
        }
        int c = getchar_timeout_us(0);
        if (c != PICO_ERROR_TIMEOUT) {
            if (c == '\r' || c == '\n') {
                if (command_length || command_overflow) {
                    command[command_length] = '\0';
                    if (!command_overflow && strcmp(command, "read") == 0) {
                        if (!print_log()) puts("EEPROM log read failed");
                    } else if (!command_overflow && strcmp(command, "erase") == 0) {
                        puts(erase_log() ? "Log erased" : "EEPROM log erase failed");
                    } else {
                        puts("Unknown command; use read or erase");
                    }
                    command_length = 0;
                    command_overflow = false;
                }
            } else if (command_length < sizeof(command) - 1 && !command_overflow) {
                command[command_length++] = (char)c;
            } else {
                command_overflow = true;
            }
        }
        sleep_ms(1);
    }
}
