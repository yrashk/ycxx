extern "C" {
#include "api.h"
}

int main() {
    const unsigned char bytes[12] = {};
    int words[12] = {};
    Cursor cursor{43, bytes + 1, words + 4, 59};
    advance(&cursor, 5);
    if (cursor.source != bytes + 6 || cursor.target != words + 9) return 1;
    retreat(&cursor, 3);
    if (cursor.source != bytes + 3 || cursor.target != words + 6) return 2;
    if (stagger(&cursor, 2) != 3) return 3;
    if (cursor.source != bytes + 5 || cursor.target != words + 3) return 4;
    advance(&cursor, -2);
    if (cursor.source != bytes + 3 || cursor.target != words + 1) return 5;
    return cursor.prefix != 43 || cursor.suffix != 59;
}
