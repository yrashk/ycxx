struct Entry {
    int id;
    int pad[2];
    unsigned mark;
};

struct Table {
    Entry entries[3];
    int limit;
};

extern "C" Table inventory;

extern "C" int observe() {
    for (const Entry &entry : inventory.entries) {
        if (entry.pad[0] != 0 || entry.pad[1] != 0)
            return 1;
    }
    if (inventory.entries[0].id != 11 || inventory.entries[0].mark != 12)
        return 2;
    if (inventory.entries[1].id != 0 || inventory.entries[1].mark != 0)
        return 3;
    if (inventory.entries[2].id != 31 || inventory.entries[2].mark != 33)
        return 4;
    if (inventory.limit != 40)
        return 5;
    return 0;
}
