#include "api.h"

const char *color(int code) {
    static struct { int code; const char *text; } rows[] = {
        {6, "red"},
        {14, "tan"},
        {21, "ash"}
    };
    int i;
    for (i = 0; i < 3; ++i) {
        if (rows[i].code == code)
            return rows[i].text;
    }
    return 0;
}

const char *sound(int code) {
    static struct { int code; const char *text; } rows[] = {
        {14, "tap"},
        {6, "pop"}
    };
    int i;
    for (i = 0; i < 2; ++i) {
        if (rows[i].code == code)
            return rows[i].text;
    }
    return 0;
}
