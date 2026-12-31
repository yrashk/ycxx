extern "C" {
#include "api.h"
}

int main() {
    const int words[] = {13, -17, 19, 23, -29};
    unsigned char bytes[] = {31, 37, 239};
    View view{41, words + 1, bytes};
    if (word_at(&view, -1) != 13 || word_at(&view, 3) != -29) return 1;
    if (byte_at(&view, 2) != 242) return 2;
    if (word_address(&view, -1) != words || word_address(&view, 4) != words + 5) return 3;
    view.words = words + 3;
    if (word_at(&view, 0) != 23 || word_address(&view, 1) != words + 4) return 4;
    return view.tag != 41 || view.words != words + 3 || view.bytes != bytes;
}
