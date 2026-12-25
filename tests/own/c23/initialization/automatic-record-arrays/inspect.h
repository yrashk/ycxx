int inspect(struct Cell *base, struct Cell *selected, int i) {
    if (selected != base + i) return 1;
    for (int j = 0; j < 3; ++j) {
        if (base[j].key != 0 || base[j].next != 0 || base[j].flag != Clear) return 2;
    }
    selected->next = base;
    selected->flag = Set;
    selected->key = 39;
    return 0;
}
