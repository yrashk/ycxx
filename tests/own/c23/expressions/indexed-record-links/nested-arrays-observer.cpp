struct Entry {
    int pad[2];
    Entry *next;
    unsigned mark;
};

struct Table {
    Entry entries[3];
};

extern "C" Table catalog;

static bool empty(const Table &table) {
    for (const Entry &entry : table.entries) {
        if (entry.pad[0] != 0 || entry.pad[1] != 0)
            return false;
        if (entry.next != nullptr || entry.mark != 0)
            return false;
    }
    return true;
}

extern "C" int inspect(Table *local) {
    if (!empty(catalog))
        return 3;
    if (local == nullptr || local == &catalog || !empty(*local))
        return 4;
    return 0;
}
