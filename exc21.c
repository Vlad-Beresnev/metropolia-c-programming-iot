#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LINESIZE 256
#define FILENAMESIZE 128

/* Lectures 08 (loops over strings) + 14 (XOR ^):
   XOR all chars after '$' and before '*', compare to hex after '*'.
   Returns 1 if checksum matches, 0 otherwise. */
int checksum_ok(const char *line) {
    int checksum = 0;
    int i = 1;
    int star = -1;
    unsigned int expected = 0;

    /* line must start with '$' (checked by caller), find '*' */
    for (i = 1; line[i] != '\0' && line[i] != '\n'; i++) {
        if (line[i] == '*') {
            star = i;
            break;
        }
    }
    if (star < 0) {
        return 0;
    }

    /* Lecture 14, p.4: bitwise XOR */
    for (i = 1; i < star; i++) {
        checksum ^= (unsigned char)line[i];
    }

    /* sscanf family is Lectures 08 (p.15) + 10: parse two-digit hex */
    if (sscanf(&line[star + 1], "%2x", &expected) != 1) {
        return 0;
    }

    return (checksum & 0xFF) == (int)expected;
}

int main(void) {
    char filename[FILENAMESIZE];
    char line[LINESIZE];
    size_t len = 0;
    FILE *my_file = NULL;

    printf("Enter file name: ");
    if (fgets(filename, sizeof(filename), stdin) == NULL) {
        return 1;
    }
    /* Lecture 08, p.18: fgets keeps newline, strip it */
    len = strlen(filename);
    if (len > 0 && filename[len - 1] == '\n') {
        filename[len - 1] = '\0';
    }

    /* Lecture 10, p.5-6: fopen + NULL check */
    my_file = fopen(filename, "r");
    if (my_file == NULL) {
        fprintf(stderr, "Error: %s wasn't openned!\n", filename);
        exit(1);
    }

    /* Lecture 10, p.11: fgets loop */
    while (fgets(line, sizeof(line), my_file) != NULL) {
        int has_star = 0;
        int ends_newline = 0;

        /* Only lines starting with '$' with '*' later qualify */
        if (line[0] != '$') {
            continue;
        }
        for (int i = 1; line[i] != '\0' && line[i] != '\n'; i++) {
            if (line[i] == '*') {
                has_star = 1;
                break;
            }
        }
        if (!has_star) {
            continue;
        }

        len = strlen(line);
        if (len > 0 && line[len - 1] == '\n') {
            ends_newline = 1;
        }

        if (checksum_ok(line)) {
            if (ends_newline) {
                printf("[ OK ] %s", line);
            } else {
                printf("[ OK ] %s\n", line);
            }
        } else {
            if (ends_newline) {
                printf("[FAIL] %s", line);
            } else {
                printf("[FAIL] %s\n", line);
            }
        }
    }

    fclose(my_file);
    return 0;
}
