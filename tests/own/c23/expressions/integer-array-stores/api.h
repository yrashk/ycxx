struct Header {
    unsigned char before;
    unsigned char raw[3];
    unsigned char after;
};
struct Counters {
    short delta[3];
    unsigned long total[3];
    bool active[3];
};

int extract(struct Header *, int, unsigned long);
int bump(struct Header *, int, int);
int replace(struct Counters *, int, int, unsigned long);
int advance(struct Counters *, int, int, unsigned long);
