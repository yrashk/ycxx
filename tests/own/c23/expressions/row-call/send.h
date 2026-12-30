#include "api.h"

void send_group(struct Canvas *canvas, int i) {
    paint((canvas->pixels[i]), 37, sizeof(canvas->pixels[i]));
}

int send_bare(struct Canvas *canvas, int i) {
    mark(canvas->pixels[i++]);
    inspect(canvas->pixels[i]);
    return i;
}

void send_const(const struct Canvas *canvas, int i) {
    inspect((canvas->pixels[i]));
}
