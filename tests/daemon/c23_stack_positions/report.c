// Host-only C23 harness. Build this translation unit with the native C driver.
#include <stdio.h>
#include "probe.h"

static const char *const label[] = {
    "", "first.a[0]", "between", "last.a[0]", "last.a[1]", "last.a[2]", "end", "p9"
};

typedef int Sender(int, int, int, int);

static int measure(int n, int receive(int), Sender *send)
{
    int failed = 0;
    int callee[8] = {0};
    int exact[8] = {0};
    int extended[8] = {0};
    int limit = n == 8 ? 24 : 28;
    int last = n == 8 ? 6 : 7;
    for (int id = 1; id <= last; ++id) {
        int tag = receive(id);
        if (tag < 64 || tag >= 128 || (tag & 3)) {
            printf("%d callee %s invalid tag\n", n, label[id]);
            return 1;
        }
        callee[id] = tag - 64;
        printf("%d callee %s SP+%d\n", n, label[id], callee[id]);
        for (int j = 1; j < id; ++j)
            if (callee[j] == callee[id]) failed = 1;
    }
    for (int extra = 0; extra <= 1; ++extra) {
        const char *shape = extra ? "extended" : "exact";
        int *positions = extra ? extended : exact;
        for (int id = 1; id <= last; ++id) positions[id] = -1;
        for (int off = 0; off < (extra ? 56 : limit); off += 4) {
            int a = send(off, 13000, 13000, extra);
            int b = send(off, 27000, 27000, extra);
            int blank = send(off, 32000, 13000, extra);
            if (a != b || blank || a < 0 || a > last || (a && positions[a] != -1)) {
                printf("%d caller %s SP+%d ambiguous\n", n, shape, off);
                failed = 1;
            } else if (a) {
                positions[a] = off;
                printf("%d caller %s %s SP+%d\n", n, shape, label[a], off);
            }
        }
    }
    for (int id = 1; id <= last; ++id) {
        if (extended[id] != callee[id] || (extended[id] < limit ? extended[id] : -1) != exact[id]) {
            printf("%d %s observations disagree or incomplete\n", n, label[id]);
            failed = 1;
        }
        if (exact[id] == -1)
            printf("%d %s no exact caller observation\n", n, label[id]);
    }
    return failed;
}

int main(void)
{
    int a = measure(8, from8, send8);
    int b = measure(9, from9, send9);
    return a || b;
}
