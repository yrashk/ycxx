int main(void) {
    struct Counters c = {0U, 255, 71, 65535, -300, 0xffffffffUL};
    if (advance(&c)) return 1;
    if (c.type != 0xffffffffU || c.byte != 0 || c.guard != 71) return 2;
    if (c.small != 0 || c.delta != -301 || c.wide != 0x100000000UL) return 3;
    return local();
}
