int main(void) {
    struct Header h = {5, {7, 11, 29}, 17};
    if (extract(&h, 1, 0x1000000f3UL) || h.raw[1] != 19) return 1;
    if (bump(&h, 1, 250) != 2 || h.raw[1] != 13) return 2;
    if (h.before != 5 || h.raw[0] != 7 || h.raw[2] != 29 || h.after != 17) return 3;

    struct Counters c = {{-7, 11, -13}, {17, 19, 23}, {true, false, true}};
    if (replace(&c, 1, -32000, 0x100000000UL) != 2) return 4;
    if (c.delta[1] != -32000 || c.total[1] != 0x100000000UL || !c.active[1]) return 5;
    if (advance(&c, 1, 37, 0x200000005UL) != 2) return 6;
    if (c.delta[1] != -31963 || c.total[1] != 0x300000005UL) return 7;
    if (replace(&c, 1, -1, 0UL) != 2 || c.active[1]) return 8;
    if (c.delta[0] != -7 || c.delta[2] != -13) return 9;
    if (c.total[0] != 17 || c.total[2] != 23) return 10;
    return !c.active[0] || !c.active[2];
}
