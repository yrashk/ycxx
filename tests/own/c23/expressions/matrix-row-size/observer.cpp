extern "C" {
#include "api.h"
}

static Sheet sheet{2, {}, 101};
static int probes;
static int calls;
static bool failed;

extern "C" int next_row() {
    ++probes;
    return 1;
}

extern "C" void measure(void *data, unsigned long bytes) {
    ++calls;
    if (data != &sheet.rows[sheet.active][0] || bytes != 7 * sizeof(short)) {
        failed = true;
        return;
    }
    static_cast<short *>(data)[6] = calls == 1 ? 71 : -53;
}

int main() {
    send_row(&sheet);
    if (failed || calls != 1 || sheet.rows[2][6] != 71) return 1;
    sheet.active = 0;
    send_grouped(&sheet);
    if (failed || calls != 2 || probes != 0 || sheet.rows[0][6] != -53) return 2;
    return sheet.rows[1][6] != 0 || sheet.rows[2][6] != 71 || sheet.tail != 101;
}
