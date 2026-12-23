struct Link {
    int stamp;
    struct Link *next;
    struct Link *prev;
};

struct Cursor {
    struct Link *current;
    const struct Link *origin;
};

void reset(struct Link *);
void insert_after(struct Link *, struct Link *);
void detach(struct Link *);
void save_cursor(struct Cursor *, const struct Link *);
