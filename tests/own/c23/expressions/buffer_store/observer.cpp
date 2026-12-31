extern "C" {
#include "api.h"
}

int main() {
    unsigned char data[7] = {};
    int words[7] = {};
    Window w{37, nullptr, nullptr, nullptr, {}};
    attach(&w, data, 7, words);
    if (w.cursor != data || w.end != data + 7 || w.position != words + 7) return 1;
    attach(&w, data + 1, 3, words);
    if (w.cursor != data + 1 || w.end != data + 4 || w.position != words + 3) return 2;
    *w.cursor = 43;
    *w.position = -47;
    use_local(&w);
    if (w.cursor != w.bytes || w.end != w.bytes + 5 || w.position != words + 3) return 3;
    *w.cursor = 53;
    clear_window(&w);
    if (w.cursor || w.end || w.position) return 4;
    return data[1] != 43 || words[3] != -47 || w.bytes[0] != 53 || w.guard != 37;
}
