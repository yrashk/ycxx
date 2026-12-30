// N3096 6.5.9, 6.7.10p11 and N3220 6.7.11p11. Default initialization recurses through both arrays.
// PEER: nested-arrays-observer.cpp
// EXIT: 0
struct Entry {
    int pad[2];
    struct Entry *next;
    unsigned mark;
};

struct Table {
    struct Entry entries[3];
};

struct Table catalog = {};
int inspect(struct Table *local);

int main(void) {
    struct Table working = {};
    if (catalog.entries[2].next != 0)
        return 1;
    if (working.entries[1].next != 0)
        return 2;
    return inspect(&working);
}
