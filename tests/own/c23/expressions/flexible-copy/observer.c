// The first few data bytes can overlap trailing padding. Inspect only the
// elements beyond sizeof(struct Packet) after assigning the fixed prefix.
#include <stddef.h>
#include <stdlib.h>
#include "packet.h"

int main(void)
{
    const size_t skip = sizeof(struct Packet) - offsetof(struct Packet, data);
    const size_t extra = 16;
    struct Packet *src = malloc(sizeof *src + extra);
    struct Packet *dst = malloc(sizeof *dst + extra);
    if (!src || !dst) {
        free(src);
        free(dst);
        return 1;
    }
    src->id = 71;
    src->tag = 89;
    dst->id = 19;
    dst->tag = 23;
    for (size_t i = 0; i < extra; ++i) {
        src->data[skip + i] = 31 + i;
        dst->data[skip + i] = 97 + i;
    }
    int result = 0;
    if (copy_packet(dst, src) || dst->id != 71 || dst->tag != 89 || src->id != 71 || src->tag != 89)
        result = 2;
    for (size_t i = 0; i < extra; ++i)
        if (dst->data[skip + i] != 97 + i || src->data[skip + i] != 31 + i)
            result = 3;
    free(src);
    free(dst);
    return result;
}
