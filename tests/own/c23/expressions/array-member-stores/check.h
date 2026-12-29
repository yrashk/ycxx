static int calls;
int position() {
    ++calls;
    return 1;
}

int inspect(Row *p) {
    return p->before != 11 || p->values[0] != 7 || p->values[1] != 13 ||
           p->values[2] != 17 || p->after != 19;
}

int main() {
    Row r = {23, {29, 31, 37}, 41};
    if (update(&r, -513) || calls != 1) return 1;
    if (r.values[1] != -513) return 2;
    if (r.values[0] != 29 || r.values[2] != 37) return 3;
    if (r.before != 23 || r.after != 41) return 4;
    if (local(1)) return 5;
    return 0;
}
