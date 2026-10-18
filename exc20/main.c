#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "debug.h"

int read_range(int low, int high) {
    int value = 0;
    int ok = 0;
    int ch = 0;
    int count = 0;

    do {
        ok = 1;

        printf("Enter a number between %d and %d: ", low, high);

        count = scanf("%d", &value);

        if (count == EOF) {
            value = low - 1;
        } else if (count != 1) {
            printf("That is not a number. Please enter digits only.\n");
            ok = 0;
        } else if (value < low || value > high) {
            printf("%d is not between %d and %d.\n", value, low, high);
            ok = 0;
        }

        ch = getchar();
        while (ch != '\n' && ch != EOF) {
            ch = getchar();
        }
    } while (ok == 0);

    return value;
}

int main(void) {
    int level = 0;

    srand((unsigned int) time(NULL));

    level = read_range(0, 4);
    if (level < 0) {
        printf("No more input. Stopping\n");
        return 0;
    }
    set_debug_level(level);

    for (int i = 1; i <= 5; i++) {
        int msg_level = rand() % 5;
        dprintf(msg_level, "Message %d with value %d\n", i, msg_level);
    }

    return 0;
}
