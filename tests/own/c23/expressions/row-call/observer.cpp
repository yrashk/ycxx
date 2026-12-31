extern "C" {
#include "api.h"
}

static Canvas canvas{19, {}, 61};
static int calls;
static bool failed;

extern "C" void paint(void *row, int color, unsigned long bytes) {
    if (++calls != 1 || row != &canvas.pixels[2][0] || color != 37 || bytes != 5 * sizeof(short)) {
        failed = true;
        return;
    }
    static_cast<short *>(row)[4] = static_cast<short>(color);
}

extern "C" void mark(short *row) {
    if (++calls != 2 || row != &canvas.pixels[1][0]) {
        failed = true;
        return;
    }
    row[4] = -43;
}

extern "C" void inspect(const short *row) {
    ++calls;
    if (calls == 3 && row == &canvas.pixels[2][0] && row[4] == 37) return;
    if (calls == 4 && row == &canvas.pixels[1][0] && row[4] == -43) return;
    failed = true;
}

int main() {
    send_group(&canvas, 2);
    if (failed || calls != 1 || canvas.pixels[2][4] != 37) return 1;
    if (send_bare(&canvas, 1) != 2 || failed || calls != 3) return 2;
    send_const(&canvas, 1);
    if (failed || calls != 4 || canvas.pixels[1][4] != -43) return 3;
    if (canvas.pixels[0][4] || canvas.pixels[3][4]) return 4;
    return canvas.label != 19 || canvas.guard != 61;
}
