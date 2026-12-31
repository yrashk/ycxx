extern "C" {
#include "api.h"
}

static Row *saved;
static const char *text;
static int calls;

extern "C" int inspect(Row *rows) {
    ++calls;
    if (rows[0].code != 13 || rows[1].code != -7 || rows[2].code != 29)
        return 1;
    const char *a = rows[0].text;
    const char *b = rows[1].text;
    if (!a || a[0] != 'o' || a[1] != 'a' || a[2] != 'k' || a[3])
        return 2;
    if (!b || b[0] != 'r' || b[1] != 'e' || b[2] != 'e' || b[3] != 'd' || b[4])
        return 3;
    if (rows[2].text || rows[3].code || rows[3].text || rows[4].text)
        return 4;
    if (calls == 1) {
        if (rows[4].code)
            return 5;
        saved = rows;
        text = b;
        rows[4].code = 61;
    } else if (rows != saved || b != text || rows[4].code != 61) {
        return 6;
    }
    return 0;
}

int main() {
    int first = expose();
    if (first)
        return first;
    int second = expose();
    if (second)
        return second;
    return calls != 2;
}
