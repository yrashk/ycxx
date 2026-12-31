extern "C" {
#include "api.h"
}

int main() {
    unsigned char bytes[] = {7, 11, 13, 17, 19};
    int words[] = {23, 29, 31, 37, 41};
    Output out{43, bytes, words};
    if (put(&out, 1, -3) != 3) return 1;
    if (bytes[1] != static_cast<unsigned char>(-3) || words[2] != -3) return 2;
    if (combine(&out, 1, 7) != 4) return 3;
    if (bytes[1] != 4 || words[2] != -10 || bytes[3] != 22) return 4;
    if (bytes[0] != 7 || bytes[2] != 13 || bytes[4] != 19) return 5;
    if (words[0] != 23 || words[1] != 29 || words[3] != 37 || words[4] != 41) return 6;
    return out.tag != 43 || out.bytes != bytes || out.words != words;
}
