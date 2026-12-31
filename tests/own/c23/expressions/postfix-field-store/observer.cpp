extern "C" {
#include "api.h"
}

int main() {
    unsigned char bytes[] = {5, 7, 11, 13, 17};
    int words[] = {23, 29, 31, 37};
    Writer w{bytes + 1, 41, words + 1};
    emit(&w, -3);
    if (w.cursor != bytes + 2 || bytes[1] != static_cast<unsigned char>(-3)) return 1;
    skip_byte(&w);
    if (w.cursor != bytes + 3 || bytes[2] != 11) return 2;
    emit(&w, 47);
    if (w.cursor != bytes + 4 || bytes[3] != 47 || bytes[0] != 5 || bytes[4] != 17) return 3;
    replace_word(&w, -53);
    if (w.word != words + 1 || words[1] != -53) return 4;
    emit_word(&w, 61);
    if (w.word != words + 2 || words[1] != 61 || words[2] != 31) return 5;
    return words[0] != 23 || words[3] != 37 || w.guard != 41;
}
