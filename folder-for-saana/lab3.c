#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"

#define SENSOR_PIN 28
#define MOTOR_PIN_COUNT 4
#define SEQUENCE_LENGTH 8
#define STEP_DELAY_MS 3
#define MAX_SEARCH_STEPS 10000
#define CALIBRATION_ROUNDS 3
#define EIGHTHS_PER_REVOLUTION 8
#define MAX_EIGHTHS 1000
#define LINE_SIZE 80
#define SEPARATORS " \t\r\n"

static const uint motor_pins[MOTOR_PIN_COUNT] = {2, 3, 6, 13};

static const bool half_step_sequence[SEQUENCE_LENGTH][MOTOR_PIN_COUNT] = {
    {1, 0, 0, 0},
    {1, 1, 0, 0},
    {0, 1, 0, 0},
    {0, 1, 1, 0},
    {0, 0, 1, 0},
    {0, 0, 1, 1},
    {0, 0, 0, 1},
    {1, 0, 0, 1},
};

typedef struct {
    int phase;
    int steps_per_revolution;
    bool calibrated;
    bool sensor_was_high;
} motor_state;

static void init_pins(void) {
    for (int i = 0; i < MOTOR_PIN_COUNT; i++) {
        gpio_init(motor_pins[i]);
        gpio_set_dir(motor_pins[i], GPIO_OUT);
    }
    gpio_init(SENSOR_PIN);
    gpio_set_dir(SENSOR_PIN, GPIO_IN);
    gpio_pull_up(SENSOR_PIN);
}

static void step_motor(motor_state *motor, bool forward) {
    if (forward) {
        motor->phase = (motor->phase + 1) % SEQUENCE_LENGTH;
    } else {
        motor->phase = (motor->phase + SEQUENCE_LENGTH - 1) % SEQUENCE_LENGTH;
    }

    for (int i = 0; i < MOTOR_PIN_COUNT; i++) {
        gpio_put(motor_pins[i], half_step_sequence[motor->phase][i]);
    }
    sleep_ms(STEP_DELAY_MS);
}

static int steps_to_falling_edge(motor_state *motor) {
    for (int steps = 1; steps <= MAX_SEARCH_STEPS; steps++) {
        step_motor(motor, true);
        bool sensor_is_high = gpio_get(SENSOR_PIN);
        bool falling_edge = motor->sensor_was_high && !sensor_is_high;
        motor->sensor_was_high = sensor_is_high;
        if (falling_edge) {
            return steps;
        }
    }
    return -1;
}

static void calibrate(motor_state *motor) {
    motor->calibrated = false;
    motor->sensor_was_high = gpio_get(SENSOR_PIN);

    if (steps_to_falling_edge(motor) < 0) {
        puts("Calibration failed: sensor edge not found");
        return;
    }

    int total_steps = 0;
    for (int round = 0; round < CALIBRATION_ROUNDS; round++) {
        int steps = steps_to_falling_edge(motor);
        if (steps < 0) {
            puts("Calibration failed: sensor edge not found");
            return;
        }
        total_steps += steps;
    }

    motor->steps_per_revolution = (total_steps + CALIBRATION_ROUNDS / 2) / CALIBRATION_ROUNDS;
    motor->calibrated = true;
    printf("Calibrated: %d steps per revolution\n", motor->steps_per_revolution);
}

static void print_status(const motor_state *motor) {
    if (motor->calibrated) {
        printf("Calibrated: yes; steps per revolution: %d\n", motor->steps_per_revolution);
    } else {
        puts("Calibrated: no; steps per revolution: not available");
    }
}

static bool parse_eighths(const char *text, long *eighths) {
    if (text == NULL) {
        *eighths = EIGHTHS_PER_REVOLUTION;
        return true;
    }

    char *end;
    *eighths = strtol(text, &end, 10);
    bool is_whole_number = *end == '\0';
    bool is_in_range = *eighths >= -MAX_EIGHTHS && *eighths <= MAX_EIGHTHS;
    return is_whole_number && is_in_range;
}

static void run_motor(motor_state *motor, long eighths) {
    if (!motor->calibrated) {
        puts("Calibrate first");
        return;
    }

    bool forward = eighths >= 0;
    long steps = (motor->steps_per_revolution * labs(eighths) + EIGHTHS_PER_REVOLUTION / 2)
                 / EIGHTHS_PER_REVOLUTION;
    for (long i = 0; i < steps; i++) {
        step_motor(motor, forward);
    }
    puts("Done");
}

static void handle_command(motor_state *motor, char *line) {
    char *command = strtok(line, SEPARATORS);
    char *argument = strtok(NULL, SEPARATORS);
    char *extra = strtok(NULL, SEPARATORS);

    if (command == NULL) {
        return;
    }

    if (strcmp(command, "status") == 0 && argument == NULL) {
        print_status(motor);
    } else if (strcmp(command, "calib") == 0 && argument == NULL) {
        calibrate(motor);
    } else if (strcmp(command, "run") == 0 && extra == NULL) {
        long eighths;
        if (parse_eighths(argument, &eighths)) {
            run_motor(motor, eighths);
        } else {
            puts("Usage: run [integer from -1000 to 1000]");
        }
    } else {
        puts("Commands: status, calib, run [N]");
    }
}

static void read_line(char *line, size_t size) {
    size_t length = 0;
    bool too_long = false;

    while (true) {
        int c = getchar();
        bool end_of_line = c == '\r' || c == '\n';

        if (end_of_line && too_long) {
            puts("Command too long");
            length = 0;
            too_long = false;
        } else if (end_of_line && length > 0) {
            line[length] = '\0';
            return;
        } else if (!end_of_line && length < size - 1) {
            line[length] = (char)c;
            length++;
        } else if (!end_of_line) {
            too_long = true;
        }
    }
}

int main(void) {
    stdio_init_all();
    init_pins();

    motor_state motor = {0};
    char line[LINE_SIZE];

    puts("Commands: status, calib, run [N]");
    while (true) {
        read_line(line, sizeof line);
        handle_command(&motor, line);
    }
}
