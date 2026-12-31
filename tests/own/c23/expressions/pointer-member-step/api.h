struct Cursor {
    int prefix;
    const unsigned char *source;
    int *target;
    int suffix;
};

void advance(struct Cursor *, int);
void retreat(struct Cursor *, int);
int stagger(struct Cursor *, int);
