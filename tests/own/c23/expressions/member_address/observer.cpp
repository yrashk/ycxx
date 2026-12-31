extern "C" {
#include "api.h"
}

static int calls;

extern "C" int adjust(Panel *p, int *outer, int *inner, unsigned short *code) {
    ++calls;
    if (outer != &p->value || inner != &p->inner.value || code != &p->code) return 1;
    if (*outer != 37 || *inner != 17 || *code != 19) return 2;
    *outer = 41;
    *inner = -43;
    *code = 47001;
    return 0;
}

extern "C" int reset(Reading *p, int *slot) {
    ++calls;
    if (slot != &p->value || *slot != -13) return 1;
    *slot = 29;
    return 0;
}

int main() {
    Panel panel{7, 17, {23, 17}, 19, 31};
    int *outer = outer_value(&panel);
    const int *inner = inner_value(&panel);
    if (outer != &panel.value || inner != &panel.inner.value || outer == inner) return 1;
    *outer = 37;
    if (edit(&panel) || calls != 1) return 2;
    if (*outer != 41 || *inner != -43 || panel.code != 47001) return 3;
    if (panel.before != 7 || panel.inner.tag != 23 || panel.after != 31) return 4;
    return local() || calls != 2;
}
