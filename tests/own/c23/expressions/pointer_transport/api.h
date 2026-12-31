struct Context;

struct Cell {
    unsigned int mask;
    int *slot;
};

struct Task {
    struct Context *owner;
    int (*apply)(int);
    unsigned int ticket;
};

struct Cell copy_cell(struct Cell cell);
struct Task copy_task(struct Task task);
int forward(struct Cell cell, struct Task task);
int observe(struct Cell cell, struct Task task);

union U { const int *p; unsigned int n; };
union U copy_union(union U value);
