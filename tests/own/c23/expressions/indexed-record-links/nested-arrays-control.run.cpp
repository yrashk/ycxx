// [dcl.init.aggr], [expr.eq] Omitted elements receive empty initializer lists.
// EXIT: 0
struct Entry {
    int pad[2];
    Entry *next;
    unsigned mark;
};

struct Table {
    Entry entries[3];
};

Table catalog = {};

int main() {
    Table working = {};
    if (catalog.entries[2].next != nullptr || working.entries[1].next != nullptr)
        return 1;
    if (catalog.entries[1].pad[0] != 0 || working.entries[2].pad[1] != 0)
        return 2;
    if (catalog.entries[0].mark != 0 || working.entries[0].mark != 0)
        return 3;
    return 0;
}
