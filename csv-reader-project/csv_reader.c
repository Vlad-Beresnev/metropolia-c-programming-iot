#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define MAX_RECORDS 200
#define MAX_ROOMS MAX_RECORDS
#define LINE_SIZE 128
#define ROOM_NAME_SIZE 64
#define MIN_GRAPH_TEMPERATURE 0.0
#define MAX_GRAPH_TEMPERATURE 30.0
#define TEMPERATURE_PER_DASH 0.5

typedef struct {
    double temperature;
    char room[ROOM_NAME_SIZE];
} TemperatureRecord;

static void discard_rest_of_line(FILE *input)
{
    int character = 0;

    do {
        character = fgetc(input);
    } while (character != '\n' && character != EOF);
}

/* Returns 1 for a line, 0 for end of file, and -1 for an overlong line. */
static int read_line(FILE *file, char line[], int line_size)
{
    size_t length = 0;

    if (fgets(line, line_size, file) == NULL) {
        return 0;
    }

    length = strlen(line);
    if (length > 0 && line[length - 1] == '\n') {
        line[length - 1] = '\0';
        return 1;
    }

    if (!feof(file)) {
        discard_rest_of_line(file);
        return -1;
    }

    return 1;
}

static void trim_whitespace(char text[])
{
    char *start = text;
    size_t length = 0;

    while (isspace((unsigned char)*start)) {
        start++;
    }

    if (start != text) {
        memmove(text, start, strlen(start) + 1);
    }

    length = strlen(text);
    while (length > 0 && isspace((unsigned char)text[length - 1])) {
        length--;
        text[length] = '\0';
    }
}

static int parse_temperature_row(char line[], TemperatureRecord *record)
{
    char *comma = strchr(line, ',');
    char extra = '\0';

    if (comma == NULL || strchr(comma + 1, ',') != NULL) {
        return 0;
    }

    *comma = '\0';
    trim_whitespace(line);
    trim_whitespace(comma + 1);

    if (line[0] == '\0' || comma[1] == '\0') {
        return 0;
    }

    if (sscanf(line, "%lf %c", &record->temperature, &extra) != 1) {
        return 0;
    }

    if (strlen(comma + 1) >= sizeof(record->room)) {
        return 0;
    }

    strcpy(record->room, comma + 1);
    return 1;
}

static int read_temperature_file(const char filename[], TemperatureRecord records[], int capacity)
{
    FILE *file = fopen(filename, "r");
    char line[LINE_SIZE];
    int count = 0;
    int line_number = 0;
    int result = 0;

    if (file == NULL) {
        fprintf(stderr, "Error: unable to open '%s'.\n", filename);
        return -1;
    }

    result = read_line(file, line, sizeof(line));
    line_number++;
    if (result != 1) {
        fprintf(stderr, "Error: the CSV file has no valid header row.\n");
        fclose(file);
        return -1;
    }

    trim_whitespace(line);
    if (strcmp(line, "Temperature,Room") != 0) {
        fprintf(stderr, "Error: expected CSV header 'Temperature,Room'.\n");
        fclose(file);
        return -1;
    }

    while ((result = read_line(file, line, sizeof(line))) != 0) {
        TemperatureRecord record;

        line_number++;
        if (result < 0) {
            fprintf(stderr, "Warning: line %d is too long and was ignored.\n", line_number);
            continue;
        }

        trim_whitespace(line);
        if (line[0] == '\0') {
            continue;
        }

        if (!parse_temperature_row(line, &record)) {
            fprintf(stderr, "Warning: line %d is not a valid temperature record and was ignored.\n",
                    line_number);
            continue;
        }

        if (count == capacity) {
            fprintf(stderr, "Warning: maximum of %d records reached; remaining rows were ignored.\n",
                    capacity);
            break;
        }

        records[count] = record;
        count++;
    }

    fclose(file);
    return count;
}

static int collect_rooms(const TemperatureRecord records[], int record_count,
                         char rooms[][ROOM_NAME_SIZE], int capacity)
{
    int room_count = 0;

    for (int record_index = 0; record_index < record_count; record_index++) {
        int found = 0;

        for (int room_index = 0; room_index < room_count; room_index++) {
            if (strcmp(records[record_index].room, rooms[room_index]) == 0) {
                found = 1;
                break;
            }
        }

        if (!found && room_count < capacity) {
            strcpy(rooms[room_count], records[record_index].room);
            room_count++;
        }
    }

    return room_count;
}

static void print_rooms(char rooms[][ROOM_NAME_SIZE], int room_count)
{
    printf("Available rooms:\n");
    for (int index = 0; index < room_count; index++) {
        printf("%d) %s\n", index + 1, rooms[index]);
    }
}

static int read_room_selection(int room_count)
{
    char input[LINE_SIZE];
    int selection = 0;
    char extra = '\0';

    while (1) {
        printf("Select a room by number: ");
        if (fgets(input, sizeof(input), stdin) == NULL) {
            return -1;
        }

        if (strchr(input, '\n') == NULL) {
            discard_rest_of_line(stdin);
            printf("Invalid input: selection is too long.\n");
        } else if (sscanf(input, "%d %c", &selection, &extra) != 1) {
            printf("Invalid input: enter one room number.\n");
        } else if (selection < 1 || selection > room_count) {
            printf("Invalid selection: enter a number from 1 to %d.\n", room_count);
        } else {
            return selection - 1;
        }
    }
}

static void print_bar(double temperature)
{
    int dash_count = 0;

    if (temperature < MIN_GRAPH_TEMPERATURE || temperature > MAX_GRAPH_TEMPERATURE) {
        printf("X");
        return;
    }

    dash_count = (int)(temperature / TEMPERATURE_PER_DASH + 0.5);
    for (int index = 0; index < dash_count; index++) {
        printf("-");
    }
}

static void print_temperature_graph(const TemperatureRecord records[], int record_count,
                                    const char selected_room[])
{
    printf("\n%s\n", selected_room);
    for (int index = 0; index < record_count; index++) {
        if (strcmp(records[index].room, selected_room) == 0) {
            printf("%5.1f ", records[index].temperature);
            print_bar(records[index].temperature);
            printf("\n");
        }
    }
}

int main(void)
{
    TemperatureRecord records[MAX_RECORDS];
    char rooms[MAX_ROOMS][ROOM_NAME_SIZE];
    char filename[LINE_SIZE];
    int record_count = 0;
    int room_count = 0;
    int selected_room = 0;

    printf("Enter the CSV filename: ");
    if (fgets(filename, sizeof(filename), stdin) == NULL) {
        fprintf(stderr, "Error: unable to read the filename.\n");
        return 1;
    }

    if (strchr(filename, '\n') == NULL) {
        discard_rest_of_line(stdin);
        fprintf(stderr, "Error: filename is too long.\n");
        return 1;
    }

    filename[strcspn(filename, "\n")] = '\0';
    trim_whitespace(filename);
    if (filename[0] == '\0') {
        fprintf(stderr, "Error: filename cannot be empty.\n");
        return 1;
    }

    record_count = read_temperature_file(filename, records, MAX_RECORDS);
    if (record_count <= 0) {
        if (record_count == 0) {
            fprintf(stderr, "Error: no valid temperature records were found.\n");
        }
        return 1;
    }

    room_count = collect_rooms(records, record_count, rooms, MAX_ROOMS);
    print_rooms(rooms, room_count);

    selected_room = read_room_selection(room_count);
    if (selected_room < 0) {
        fprintf(stderr, "Error: unable to read the room selection.\n");
        return 1;
    }

    print_temperature_graph(records, record_count, rooms[selected_room]);
    return 0;
}
