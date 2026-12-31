struct Tile {
    int prefix;
    unsigned char cells[3][5];
    int suffix;
};

void place(struct Tile *, int, int);
int replace(struct Tile *, int, int, int);
int add(struct Tile *, int, int, int);
