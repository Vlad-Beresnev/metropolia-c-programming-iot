#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/uart.h"

#define BUTTON_PIN 9
#define LORA_UART uart1
#define LORA_TX_PIN 4
#define LORA_RX_PIN 5
#define LORA_BAUD 9600
#define RESPONSE_TIMEOUT_MS 500
#define CONNECT_ATTEMPTS 5
#define DEBOUNCE_MS 30
#define POLL_DELAY_MS 10
#define RESPONSE_SIZE 128
#define DEVEUI_BYTES 8
#define DEVEUI_TEXT_SIZE (DEVEUI_BYTES * 2 + 1)

static void init_hardware(void) {
    stdio_init_all();

    gpio_init(BUTTON_PIN);
    gpio_set_dir(BUTTON_PIN, GPIO_IN);
    gpio_pull_up(BUTTON_PIN);

    uart_init(LORA_UART, LORA_BAUD);
    gpio_set_function(LORA_TX_PIN, GPIO_FUNC_UART);
    gpio_set_function(LORA_RX_PIN, GPIO_FUNC_UART);
}

static bool button_pressed(void) {
    return !gpio_get(BUTTON_PIN);
}

static void wait_for_button_press(void) {
    while (true) {
        if (button_pressed()) {
            sleep_ms(DEBOUNCE_MS);
            if (button_pressed()) {
                return;
            }
        }
        sleep_ms(POLL_DELAY_MS);
    }
}

static void wait_for_button_release(void) {
    while (button_pressed()) {
        sleep_ms(POLL_DELAY_MS);
    }
    sleep_ms(DEBOUNCE_MS);
}

static void clear_receive_buffer(uart_inst_t *uart) {
    while (uart_is_readable(uart)) {
        uart_getc(uart);
    }
}

static bool read_line(uart_inst_t *uart, char *line, size_t size, absolute_time_t deadline) {
    size_t length = 0;

    while (!time_reached(deadline)) {
        if (!uart_is_readable(uart)) {
            continue;
        }

        char c = uart_getc(uart);
        if (c == '\n' && length > 0) {
            line[length] = '\0';
            return true;
        }
        if (c != '\r' && c != '\n' && length < size - 1) {
            line[length] = c;
            length++;
        }
    }
    return false;
}

static bool send_command(uart_inst_t *uart, const char *command, const char *expected_start,
                         char *response, size_t size) {
    clear_receive_buffer(uart);
    uart_puts(uart, command);
    uart_puts(uart, "\r\n");

    absolute_time_t deadline = make_timeout_time_ms(RESPONSE_TIMEOUT_MS);
    while (read_line(uart, response, size, deadline)) {
        if (strncmp(response, expected_start, strlen(expected_start)) == 0) {
            return true;
        }
    }
    return false;
}

static bool connect_to_module(uart_inst_t *uart) {
    char response[RESPONSE_SIZE];

    for (int attempt = 0; attempt < CONNECT_ATTEMPTS; attempt++) {
        bool answered = send_command(uart, "AT", "+AT: OK", response, sizeof response);
        if (answered && strcmp(response, "+AT: OK") == 0) {
            return true;
        }
    }
    return false;
}

static bool parse_deveui(const char *response, char *deveui) {
    const char *p = strchr(response, ',');
    if (p == NULL) {
        return false;
    }
    p++;
    while (*p == ' ') {
        p++;
    }

    int length = 0;
    for (int byte = 0; byte < DEVEUI_BYTES; byte++) {
        if (!isxdigit((unsigned char)p[0]) || !isxdigit((unsigned char)p[1])) {
            return false;
        }
        deveui[length++] = (char)tolower((unsigned char)p[0]);
        deveui[length++] = (char)tolower((unsigned char)p[1]);
        p += 2;

        bool is_last_byte = byte == DEVEUI_BYTES - 1;
        if (!is_last_byte) {
            if (*p != ':') {
                return false;
            }
            p++;
        }
    }
    deveui[length] = '\0';
    return true;
}

static void read_module_info(uart_inst_t *uart) {
    if (!connect_to_module(uart)) {
        puts("module not responding");
        return;
    }
    puts("Connected to LoRa module");

    char response[RESPONSE_SIZE];
    if (!send_command(uart, "AT+VER", "+VER:", response, sizeof response)) {
        puts("Module stopped responding");
        return;
    }
    printf("Firmware version: %s\n", response);

    if (!send_command(uart, "AT+ID=DevEui", "+ID: DevEui,", response, sizeof response)) {
        puts("Module stopped responding");
        return;
    }

    char deveui[DEVEUI_TEXT_SIZE];
    if (parse_deveui(response, deveui)) {
        printf("%s\n", deveui);
    } else {
        puts("Invalid DevEui response");
    }
}

int main(void) {
    init_hardware();

    while (true) {
        puts("Press SW0 to read LoRa module information");
        wait_for_button_press();
        read_module_info(LORA_UART);
        wait_for_button_release();
    }
}
