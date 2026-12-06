#include "stock.h"
#include <inttypes.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

bool valid_text(const char *value, size_t capacity, bool required)
{
    const unsigned char *bytes = (const unsigned char *)value;
    const unsigned char *end = memchr(bytes, 0, capacity);
    if (!end) return false;
    bool visible = false;
    while (bytes < end) {
        unsigned first = *bytes++;
        if (first < 32 || first == 127) return false;
        if (first != ' ') visible = true;
        if (first < 128) continue;
        unsigned tail;
        unsigned code;
        unsigned minimum;
        if (first >= 194 && first <= 223) {
            tail = 1; code = first & 31U; minimum = 128;
        } else if (first >= 224 && first <= 239) {
            tail = 2; code = first & 15U; minimum = 2048;
        } else if (first >= 240 && first <= 244) {
            tail = 3; code = first & 7U; minimum = 65536;
        } else return false;
        if ((size_t)(end - bytes) < tail) return false;
        for (unsigned i = 0; i < tail; ++i) {
            if ((*bytes & 192U) != 128U) return false;
            code = (code << 6) | (*bytes++ & 63U);
        }
        if (code < minimum || code > 0x10ffffU || (code >= 0xd800U && code <= 0xdfffU)
            || (code >= 128 && code <= 159)) return false;
    }
    return !required || visible;
}

static bool decimal(const char *value, size_t length, uint32_t limit, uint32_t *result)
{
    if (length == 0) return false;
    uint32_t number = 0;
    for (size_t i = 0; i < length; ++i) {
        if (value[i] < '0' || value[i] > '9') return false;
        uint32_t digit = (uint32_t)(value[i] - '0');
        if (digit > limit || number > (limit - digit) / 10) return false;
        number = number * 10 + digit;
    }
    *result = number;
    return true;
}

bool parse_uint(const char *value, uint32_t limit, uint32_t *result)
{
    return decimal(value, strlen(value), limit, result);
}

bool parse_money(const char *value, uint32_t *result)
{
    size_t whole_len = strcspn(value, ",.");
    uint32_t whole, fraction = 0;
    if (!decimal(value, whole_len, MAX_PRICE / 100, &whole)) return false;
    if (value[whole_len]) {
        const char *digits = value + whole_len + 1;
        size_t count = strlen(digits);
        if (count > 2 || !decimal(digits, count, 99, &fraction)) return false;
        if (count == 1) fraction *= 10;
    }
    if (fraction > MAX_PRICE - whole * 100) return false;
    *result = whole * 100 + fraction;
    return true;
}

void format_money(uint64_t cents, char *output, size_t capacity)
{
    char digits[24], grouped[32];
    snprintf(digits, sizeof digits, "%" PRIu64, cents / 100);
    size_t length = strlen(digits), position = 0;
    for (size_t i = 0; i < length; ++i) {
        if (i && (length - i) % 3 == 0) grouped[position++] = '.';
        grouped[position++] = digits[i];
    }
    grouped[position] = 0;
    snprintf(output, capacity, "R$ %s,%02" PRIu64, grouped, cents % 100);
}

bool valid_date(const char *value)
{
    static const unsigned days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    uint32_t year, month, day;
    if (strlen(value) != 10 || value[4] != '-' || value[7] != '-'
        || !decimal(value, 4, 9999, &year) || !year
        || !decimal(value + 5, 2, 12, &month) || !month
        || !decimal(value + 8, 2, 31, &day) || !day) return false;
    bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    return day <= days[month - 1] + (unsigned)(month == 2 && leap);
}

bool valid_stamp(const char *value)
{
    uint32_t ignored;
    if (!valid_text(value, STAMP_SIZE, true) || strlen(value) != 19
        || value[10] != ' ' || value[13] != ':' || value[16] != ':') return false;
    char date[11];
    memcpy(date, value, 10);
    date[10] = 0;
    return valid_date(date) && decimal(value + 11, 2, 23, &ignored)
        && decimal(value + 14, 2, 59, &ignored) && decimal(value + 17, 2, 59, &ignored);
}

bool timestamp_now(char output[STAMP_SIZE])
{
    time_t now = time(NULL);
    struct tm *local = now == (time_t)-1 ? NULL : localtime(&now);
    return local && strftime(output, STAMP_SIZE, "%Y-%m-%d %H:%M:%S", local) == 19
        && valid_stamp(output);
}

#ifdef _WIN32
static int read_console_line(HANDLE console, char *output, size_t capacity)
{
    static wchar_t chunk[256];
    static DWORD position, available;
    wchar_t line[NOTE_SIZE + 2];
    size_t length = 0;
    bool invalid = false;
    for (;;) {
        if (position == available) {
            if (!ReadConsoleW(console, chunk, (DWORD)(sizeof chunk / sizeof *chunk),
                              &available, NULL) || !available) return 0;
            position = 0;
        }
        wchar_t ch = chunk[position++];
        if (ch == L'\n') break;
        if (ch == 26 && !length && !invalid) return 0;
        if (!ch || length >= sizeof line / sizeof *line - 1) invalid = true;
        else line[length++] = ch;
    }
    if (length && line[length - 1] == L'\r') --length;
    line[length] = 0;
    if (invalid || !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, line, -1, output,
                                       (int)capacity, NULL, NULL)) return -1;
    return 1;
}
#endif

int read_line(FILE *input, char *output, size_t capacity)
{
    if (!capacity) return -1;
#ifdef _WIN32
    HANDLE console = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode;
    if (input == stdin && capacity <= INT32_MAX && GetConsoleMode(console, &mode))
        return read_console_line(console, output, capacity);
#endif
    size_t length = 0;
    bool invalid = false;
    bool pending_cr = false;
    int ch;
    while ((ch = fgetc(input)) != EOF && ch != '\n') {
        if (pending_cr) invalid = true;
        pending_cr = ch == '\r';
        if (pending_cr) continue;
        if (ch == 0 || length >= capacity - 1) invalid = true;
        else output[length++] = (char)ch;
    }
    if (ferror(input) || (ch == EOF && !length && !invalid && !pending_cr)) return 0;
    output[length] = 0;
    return invalid ? -1 : 1;
}

static unsigned fold(unsigned ch)
{
    return ch >= 'A' && ch <= 'Z' ? ch + ('a' - 'A') : ch;
}

int compare_text(const char *left, const char *right)
{
    while (*left && fold((unsigned char)*left) == fold((unsigned char)*right)) {
        ++left;
        ++right;
    }
    unsigned a = fold((unsigned char)*left), b = fold((unsigned char)*right);
    return (a > b) - (a < b);
}

bool contains_text(const char *text, const char *query)
{
    if (!*query) return true;
    for (; *text; ++text) {
        size_t i = 0;
        while (text[i] && query[i] && fold((unsigned char)text[i]) == fold((unsigned char)query[i])) ++i;
        if (!query[i]) return true;
    }
    return false;
}
