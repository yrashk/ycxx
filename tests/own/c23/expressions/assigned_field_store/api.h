struct Detail { int guard; int level; };
struct Unit {
    int serial;
    struct Detail detail;
    int tail;
};

struct Unit *select_unit(int);
int write_unit(int, int);
int clear_detail(int);
