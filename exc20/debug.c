#include <stdio.h>
#include <stdarg.h>
#include "debug.h"

/* Lecture 13, p.6: static global is visible to all functions
   in this file but not globally (not via extern). */
static int current_level = 0;

void set_debug_level(int debug_level) {
    current_level = debug_level;
}

int dprintf(int debug_level, const char *fmt, ...) {
    va_list args;
    int count;

    /* Lecture 15-style rule from spec: print only if level <= stored level */
    if (debug_level > current_level) {
        return 0;
    }

    fprintf(stderr, "[DBG%d] ", debug_level);

    /* Lecture 16, p.2-4: va_start / vfprintf / va_end pattern */
    va_start(args, fmt);
    count = vfprintf(stderr, fmt, args);
    va_end(args);

    return count;
}
