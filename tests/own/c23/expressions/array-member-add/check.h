int inspect(Block *p) {
    return p->before != 11 || p->lane[0] != 13 || p->lane[1] != 17 ||
           p->lane[2] != -8 || p->after != 23;
}

int main() {
    if (local(-29, 2)) return 1;
    Block b = {31, {37, 41, 43}, 47};
    if (advance(&b, 1, -53, 7) != 2) return 2;
    if (b.lane[0] != 37 || b.lane[1] != -5 || b.lane[2] != 43) return 3;
    if (advance(&b, 0, 11, -3) != 1) return 4;
    if (b.lane[0] != 45 || b.lane[1] != -5 || b.lane[2] != 43) return 5;
    return b.before != 31 || b.after != 47;
}
