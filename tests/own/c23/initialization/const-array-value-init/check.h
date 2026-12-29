static int visits;

int inspect(Frame *p, int mode) {
    if (mode != visits) return 1;
    ++visits;
    if (p->before != (mode == 0 ? 0 : mode == 1 ? 13 : 17)) return 2;
    if (p->after != (mode == 2 ? -23 : 0)) return 3;
    for (int i = 0; i < 3; ++i) {
        if (p->values[i] != 0) return 4;
    }
    return 0;
}

int main() {
    return exercise() || visits != 3;
}
