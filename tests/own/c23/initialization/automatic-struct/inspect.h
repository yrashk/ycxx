int idle(struct Meter *m, int input) {
    return m->total + input;
}

int inspect(struct Meter *m, int mode) {
    if (mode == 1) {
        if (m->step != idle || m->total != 17 || m->runs != 0x80000003U) return 1;
        if (m->step(m, 5) != 22) return 2;
    } else if (mode == 2) {
        if (m->step != nullptr || m->total != 29 || m->runs != 7U) return 3;
    } else if (mode == 3) {
        if (m->step != nullptr || m->total != 0 || m->runs != 0U) return 4;
    } else {
        return 5;
    }
    m->total = 43;
    m->runs = 31U;
    m->step = idle;
    return 10 + mode;
}
