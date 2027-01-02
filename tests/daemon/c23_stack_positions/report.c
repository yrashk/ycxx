// Host-only C23 harness. Build this translation unit with the native C driver.
#include <stdio.h>
#include "probe.h"

static const char *const label[] = {
    "", "first.a[0]", "between", "last.a[0]", "last.a[1]", "last.a[2]", "end", "p9"
};

typedef int Sender(int, int, int, int);

static int measure(const char *n, int receive(int), Sender *send, int limit, int last,
                   const char *const names[])
{
    int failed = 0;
    int callee[8] = {0};
    int exact[8] = {0};
    int extended[8] = {0};
    for (int id = 1; id <= last; ++id) {
        int tag = receive(id);
        if (tag < 64 || tag >= 128 || (tag & 3)) {
            printf("%s callee %s invalid tag\n", n, names[id]);
            return 1;
        }
        callee[id] = tag - 64;
        printf("%s callee %s SP+%d\n", n, names[id], callee[id]);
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
                printf("%s caller %s SP+%d ambiguous\n", n, shape, off);
                failed = 1;
            } else if (a) {
                positions[a] = off;
                printf("%s caller %s %s SP+%d\n", n, shape, names[a], off);
            }
        }
    }
    for (int id = 1; id <= last; ++id) {
        if (extended[id] != callee[id] || (extended[id] < limit ? extended[id] : -1) != exact[id]) {
            printf("%s %s observations disagree or incomplete\n", n, names[id]);
            failed = 1;
        }
        if (exact[id] == -1)
            printf("%s %s no exact caller observation\n", n, names[id]);
    }
    return failed;
}

int main(void)
{
    static const char *const tail[] = {"", "last.a[0]", "last.a[1]", "last.a[2]", "end", "p9"};
    static const char *const pair[] = {"", "first.a[0]", "second.a[0]", "end"};
    int failed = measure("8", from8, send8, 24, 6, label);
    failed |= measure("9", from9, send9, 28, 7, label);
    failed |= measure("last9", from_last9, send_last9, 20, 5, tail);
    failed |= measure("last7", from_last7, send_last7, 8, 4, tail);
    failed |= measure("pair8", from_pair8, send_pair8, 12, 3, pair);
    return failed;
}
