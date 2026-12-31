// Both lengths exceed the fixed prefix. Use different allocations of each type.
#include <stdlib.h>
#include "tape.h"

static int check(int n)
{
    struct Tape *words = malloc(sizeof *words + n * sizeof words->data[0]);
    struct Bytes *bytes = malloc(sizeof *bytes + n * sizeof bytes->raw[0]);
    if (!words || !bytes) {
        free(words);
        free(bytes);
        return 1;
    }
    words->id = 271;
    bytes->count = n;
    bytes->tag = 157;
    for (int i = 0; i < n; ++i) {
        words->data[i] = 13 * i - 93;
        bytes->raw[i] = 89 + i;
    }

    int result = 0;
    // raw[0] can begin before sizeof(struct Bytes). Check both ends.
    if (read_word(words, n - 1) != 13 * (n - 1) - 93 || read_byte(bytes, 0) != 89)
        result = 2;
    if (write_word(words, n - 2, -30001) != n - 1 || write_byte(bytes, 0, 227) != 1)
        result = 3;
    if (words->id != 271 || bytes->count != n || bytes->tag != 157)
        result = 4;
    for (int i = 0; i < n; ++i) {
        if (words->data[i] != (i == n - 2 ? -30001 : 13 * i - 93))
            result = 5;
        if (bytes->raw[i] != (i == 0 ? 227 : 89 + i))
            result = 6;
    }
    if (read_word(words, n - 2) != -30001 || read_byte(bytes, n - 1) != 89 + n - 1)
        result = 7;
    free(words);
    free(bytes);
    return result;
}

int main(void)
{
    int first = check(11);
    return first ? first : check(67);
}
