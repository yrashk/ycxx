struct Grid {
    int prefix;
    unsigned short codes[2][5];
    int weights[3];
};

int inspect(const struct Grid *, const unsigned short *, const int *);
int ends(const struct Grid *, const unsigned short *, const int *);
int select_cell(const struct Grid *, int, int);
int local(void);
