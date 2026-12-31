struct Reading {
    int tag;
    int value;
};

struct Panel {
    int before;
    int value;
    struct Reading inner;
    unsigned short code;
    int after;
};

int *outer_value(struct Panel *);
const int *inner_value(const struct Panel *);
int edit(struct Panel *);
int local(void);

int adjust(struct Panel *, int *, int *, unsigned short *);
int reset(struct Reading *, int *);
