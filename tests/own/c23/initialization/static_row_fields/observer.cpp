extern "C" {
#include "api.h"
}

static Row *first;
static int visits;

extern "C" int inspect_rows(Row *rows) {
    ++visits;
    if (rows[0].start != 29 || rows[0].stop != 11 || rows[0].step != -3)
        return 1;
    if (rows[1].start || rows[1].stop != 43 || rows[1].step != 5)
        return 2;
    if (rows[2].start != 13 || rows[2].step != 17)
        return 3;
    if (rows[3].start != 19 || rows[3].stop != 31 || rows[3].step != 2)
        return 4;
    if (rows[4].start || rows[4].stop || rows[4].step)
        return 5;
    if (visits == 1) {
        if (rows[2].stop)
            return 6;
        first = rows;
        rows[2].stop = 61;
    } else if (rows != first || rows[2].stop != 61) {
        return 7;
    }
    return 0;
}

int main() {
    int result = expose_rows();
    if (result)
        return result;
    result = expose_rows();
    if (result)
        return result;
    return visits != 2;
}
