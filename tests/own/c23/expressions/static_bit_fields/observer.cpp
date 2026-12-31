extern "C" {
#include "api.h"
extern Stamp ordered;
extern Stamp revised;
extern Stamp blank;
}

static int visits;
static Stamp *first;

extern "C" int inspect_stamps(Stamp *rows) {
    ++visits;
    if (rows[0].kind != 27 || rows[0].zone != 195 || rows[0].serial != 53) return 1;
    if (rows[1].kind || rows[1].delta != -1 || rows[1].zone != 17 || rows[1].serial != -29) return 2;
    if (rows[2].kind != 6 || rows[2].delta != 324 || rows[2].zone || rows[2].serial) return 3;
    if (rows[3].kind || rows[3].delta || rows[3].zone || rows[3].serial) return 4;
    if (visits == 1) {
        if (rows[0].delta != -711) return 5;
        first = rows;
        rows[0].delta = 843;
    } else if (rows != first || rows[0].delta != 843) {
        return 6;
    }
    return 0;
}

int main() {
    // On supported targets the low eleven bits of 1800 represent -248.
    if (ordered.kind != 11 || ordered.delta != -248 || ordered.zone != 199 || ordered.serial != -41) return 7;
    if (revised.kind != 2 || revised.delta != -501 || revised.zone != 219 || revised.serial) return 8;
    if (blank.kind || blank.delta || blank.zone || blank.serial) return 9;
    int result = expose_stamps();
    if (result) return result;
    result = expose_stamps();
    if (result) return result;
    return visits != 2;
}
