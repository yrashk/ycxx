enum Flag { Clear, Set };
struct Cell {
    int key;
    struct Cell *next;
    enum Flag flag;
};
int inspect(struct Cell *base, struct Cell *selected, int i);
int exercise(int i);
