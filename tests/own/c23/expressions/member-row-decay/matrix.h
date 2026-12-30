struct Board {
    unsigned int active;
    signed short cells[3][5];
    int guard;
};
typedef struct {
    int guard;
    const int cells[4][3];
    unsigned int active;
} Map;

int select_row(struct Board *);
int read_row(const struct Board *);
int map_row(Map *);
int write_back(struct Board *, short *);
int inspect(const struct Board *, const short *);
int inspect_map(Map *, const int *);
