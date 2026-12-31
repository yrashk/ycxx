struct Board {
    int guard;
    int lane[4];
    unsigned char grid[2][3];
    int tail;
};

int advance(struct Board *, int);
int retreat(struct Board *, int);
int raise_cell(struct Board *, int, int);
int lower_cell(struct Board *, int, int);
int step(struct Board *, int, int);
