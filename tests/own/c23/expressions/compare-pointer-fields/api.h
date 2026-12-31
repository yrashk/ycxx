struct Range {
    unsigned char *cursor;
    int guard;
    const unsigned char *end;
};

int before(const struct Range *);
int after(const struct Range *);
int at_most(const struct Range *);
int at_least(const struct Range *);
