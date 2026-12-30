#include "frame.h"
int inspect(struct Frame *, int);

int exercise(void) {
    struct Frame empty = {};
    struct Frame omitted = {13};
    struct Frame explicit_member = {17, {}, -23};
    if (inspect(&empty, 0)) return 1;
    if (inspect(&omitted, 1)) return 2;
    if (inspect(&explicit_member, 2)) return 3;
    return 0;
}
