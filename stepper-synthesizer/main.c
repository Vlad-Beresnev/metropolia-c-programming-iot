#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"

#define MOTOR_PIN_COUNT 4u
#define PHASE_COUNT 8u
#define KEY_NOTE_US 180000u
#define BAR_WIDTH 24u
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

typedef struct { uint16_t delay_us; uint32_t duration_us; } Note;
#include "songs.h"
#include "riff.h"

typedef struct { const char *title; const Note *notes; unsigned count; } Song;
static const Song songs[] = {
    {"Smoke on the Water - Deep Purple", riff_notes, COUNT(riff_notes)},
    {"Fur Elise - Ludwig van Beethoven", elise_notes, COUNT(elise_notes)},
    {"Turkish March - Wolfgang Amadeus Mozart", mozart_notes, COUNT(mozart_notes)},
    {"Prelude in C Major - Johann Sebastian Bach", bach_notes, COUNT(bach_notes)}
};
static const uint motor_pins[MOTOR_PIN_COUNT] = {2, 3, 6, 13};
static const bool phases[PHASE_COUNT][MOTOR_PIN_COUNT] = {
    {1,0,0,0}, {1,1,0,0}, {0,1,0,0}, {0,1,1,0},
    {0,0,1,0}, {0,0,1,1}, {0,0,0,1}, {1,0,0,1}
};

typedef enum { COMPOSE, LISTEN } Mode;
typedef enum { STOPPED, PLAYING, PAUSED } Status;
typedef struct {
    Mode mode;
    Status status;
    unsigned selected, phase, index;
    uint64_t position_us, duration_us, note_elapsed_us, last_tick_us, next_step_us, last_draw_us;
    bool sharp, coils_on;
} Player;

static void release_motor(Player *p) {
    if (!p->coils_on) return;
    for (unsigned i = 0; i < MOTOR_PIN_COUNT; ++i) gpio_put(motor_pins[i], false);
    p->coils_on = false;
}
static void motor_step(Player *p) {
    p->phase = (p->phase + 1u) % PHASE_COUNT;
    for (unsigned i = 0; i < MOTOR_PIN_COUNT; ++i) gpio_put(motor_pins[i], phases[p->phase][i]);
    p->coils_on = true;
}
static uint64_t song_duration(const Song *song) {
    uint64_t sum = 0;
    for (unsigned i = 0; i < song->count; ++i) sum += song->notes[i].duration_us;
    return sum;
}
static void reset_song(Player *p, unsigned index, bool start) {
    release_motor(p);
    p->selected = index % COUNT(songs);
    p->index = 0;
    p->position_us = p->note_elapsed_us = 0;
    p->duration_us = song_duration(&songs[p->selected]);
    p->status = start ? PLAYING : STOPPED;
    p->last_tick_us = p->next_step_us = time_us_64();
}
static void display(const Player *p) {
    const Song *song = &songs[p->selected];
    unsigned elapsed = (unsigned)(p->position_us / 1000000u);
    unsigned total = (unsigned)(p->duration_us / 1000000u);
    unsigned filled = p->duration_us ? (unsigned)(p->position_us * BAR_WIDTH / p->duration_us) : 0;
    if (filled > BAR_WIDTH) filled = BAR_WIDTH;
    printf("\033[H\033[2J");
    puts("+----------------------------------------+");
    puts("|          STEPPER SYNTHESIZER           |");
    puts("+----------------------------------------+");
    printf(" MODE: %s\n", p->mode == COMPOSE ? "COMPOSE" : "LISTEN");
    if (p->mode == COMPOSE) {
        printf(" Sharp for next note: %s\n\n", p->sharp ? "ON" : "off");
        puts("  1 2 3 4 5 6 7     highest octave");
        puts("  q w e r t y u");
        puts("  a s d f g h j");
        puts("  z x c v b n m     lowest octave");
        puts("\n SPACE then key: sharp   ESC: cancel sharp");
        puts(" TAB or ENTER: listen mode");
    } else {
        const char *status = p->status == PLAYING ? "PLAYING" : p->status == PAUSED ? "PAUSED" : "STOPPED";
        // Save the actual position after the title, even when text wraps.
        printf(" %s\n %s\n\0337 [", status, song->title);
        for (unsigned i = 0; i < BAR_WIDTH; ++i) putchar(i < filled ? '*' : '-');
        printf("] %02u:%02u / %02u:%02u\n\n", elapsed/60, elapsed%60, total/60, total%60);
        puts(" SONGS");
        for (unsigned i = 0; i < COUNT(songs); ++i)
            printf(" %c %u. %s\n", i == p->selected ? '>' : ' ', i + 1, songs[i].title);
        puts("\n 1-4: Play     SPACE: Pause / resume");
        puts(" <- / ->: Previous / next    S: Stop");
        puts(" TAB or C: Compose mode");
    }
    fflush(stdout);
}

// Update only the changing player lines to avoid clearing the whole terminal.
static void display_progress(const Player *p) {
    unsigned elapsed = (unsigned)(p->position_us / 1000000u);
    unsigned total = (unsigned)(p->duration_us / 1000000u);
    unsigned filled = p->duration_us ? (unsigned)(p->position_us * BAR_WIDTH / p->duration_us) : 0;
    if (filled > BAR_WIDTH) filled = BAR_WIDTH;
    // Status changes trigger a full redraw; only progress changes periodically.
    printf("\0338\033[2K [");
    for (unsigned i = 0; i < BAR_WIDTH; ++i) putchar(i < filled ? '*' : '-');
    printf("] %02u:%02u / %02u:%02u", elapsed / 60, elapsed % 60, total / 60, total % 60);
    fflush(stdout);
}
static void update_playback(Player *p, uint64_t now) {
    if (p->status != PLAYING) return;
    uint64_t delta = now - p->last_tick_us;
    p->last_tick_us = now;
    const Song *song = &songs[p->selected];
    while (delta && p->index < song->count) {
        uint64_t remaining = song->notes[p->index].duration_us - p->note_elapsed_us;
        uint64_t advance = delta < remaining ? delta : remaining;
        p->note_elapsed_us += advance;
        p->position_us += advance;
        delta -= advance;
        if (p->note_elapsed_us == song->notes[p->index].duration_us) {
            release_motor(p);
            ++p->index;
            p->note_elapsed_us = 0;
            p->next_step_us = now;
        }
    }
    if (p->index >= song->count) {
        release_motor(p);
        p->status = STOPPED;
        p->position_us = p->duration_us;
        return;
    }
    unsigned delay = song->notes[p->index].delay_us;
    if (!delay) release_motor(p);
    else if (now >= p->next_step_us) {
        motor_step(p);
        p->next_step_us = now + delay;
    }
}
static void compose_key(Player *p, int c) {
    static const char keys[] = "zxcvbnmasdfghjqwertyu1234567";
    static const unsigned natural[] = {956,852,759,716,638,568,506};
    static const unsigned sharp[] = {902,804,0,676,602,536,0};
    if (c == ' ') { p->sharp = true; return; }
    if (c == 27) { p->sharp = false; return; }
    if (c < 1 || c > 127) return;
    const char *key = strchr(keys, c);
    if (!key) return;
    unsigned index = (unsigned)(key - keys), octave = index / 7u, note = index % 7u;
    unsigned delay = (p->sharp ? sharp[note] : natural[note]) >> octave;
    p->sharp = false;
    if (!delay) return;
    uint64_t end = time_us_64() + KEY_NOTE_US;
    while (time_us_64() < end) { motor_step(p); sleep_us(delay); }
    release_motor(p);
}

// screen and common terminals send arrows as ESC [ C/D or ESC O C/D.
static int arrow_key(unsigned *state, int c) {
    if (*state == 0) {
        if (c == 27) *state = 1;
        return 0;
    }
    if (*state == 1) {
        *state = (c == '[' || c == 'O') ? 2u : 0u;
        return 0;
    }
    *state = 0;
    return c == 'C' ? 1 : c == 'D' ? -1 : 0;
}

int main(void) {
    stdio_init_all();
    for (unsigned i = 0; i < MOTOR_PIN_COUNT; ++i) {
        gpio_init(motor_pins[i]); gpio_set_dir(motor_pins[i], GPIO_OUT); gpio_put(motor_pins[i], false);
    }
    Player p = {0};
    unsigned arrow_state = 0;
    p.mode = COMPOSE;
    reset_song(&p, 0, false);
    display(&p);
    while (true) {
        uint64_t now = time_us_64();
        update_playback(&p, now);
        int c = getchar_timeout_us(0);
        bool refresh = false;
        if (c != PICO_ERROR_TIMEOUT) {
            if (p.mode == COMPOSE) {
                if (c == '\t' || c == '\r' || c == '\n') {
                    p.mode = LISTEN; p.sharp = false; arrow_state = 0; release_motor(&p);
                } else compose_key(&p, c);
                refresh = true;
            } else if (arrow_state || c == 27) {
                int direction = arrow_key(&arrow_state, c);
                if (direction != 0) {
                    unsigned next = direction > 0 ? (p.selected + 1u) % COUNT(songs) :
                                                    (p.selected + COUNT(songs) - 1u) % COUNT(songs);
                    reset_song(&p, next, true);
                    refresh = true;
                }
            } else if (c == '\t' || c == 'c' || c == 'C') {
                reset_song(&p, p.selected, false); p.mode = COMPOSE; refresh = true;
            } else if (c >= '1' && c < '1' + (int)COUNT(songs)) {
                reset_song(&p, (unsigned)(c - '1'), true); refresh = true;
            } else if (c == 's' || c == 'S') {
                reset_song(&p, p.selected, false); refresh = true;
            } else if (c == ' ') {
                if (p.status == PLAYING) { p.status = PAUSED; release_motor(&p); }
                else if (p.status == PAUSED) { p.status = PLAYING; p.last_tick_us = p.next_step_us = now; }
                else reset_song(&p, p.selected, true);
                refresh = true;
            }
        }
        now = time_us_64();
        if (refresh || (p.mode == LISTEN && now - p.last_draw_us >= 1000000u)) {
            if (refresh) display(&p);
            else display_progress(&p);
            p.last_draw_us = time_us_64();
            // Rendering takes time; do not skip notes while writing to UART.
            if (p.status == PLAYING) p.last_tick_us = p.last_draw_us;
        }
        tight_loop_contents();
    }
}
