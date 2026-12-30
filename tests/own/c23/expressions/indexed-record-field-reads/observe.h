int populate(struct Chain *chain) {
    chain->prefix = 37;
    chain->entries[0].mark = 11U;
    chain->entries[0].delta = -13;
    chain->entries[1].mark = 0xf1234567U;
    chain->entries[1].delta = 17;
    chain->entries[2].mark = 23U;
    chain->entries[2].delta = -29;
    chain->suffix = 41;
    return 0;
}

int main(void) {
    struct Chain chain = {};
    if (check() || populate(&chain)) return 1;
    if (sample(&chain, 0) != 87) return 2;
    if (sample(&chain, 1) != 217) return 3;
    return sample(&chain, 2) != 271;
}
