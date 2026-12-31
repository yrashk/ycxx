struct Transfer {
    int tag;
    const unsigned char *source;
    unsigned char *target;
};

typedef enum { Skipped = -19, Moved = 31 } Result;

void transfer(const void *, void *);
int compare_bytes(const unsigned char *, const unsigned char *);
Result confirm(const void *, void *);

void forward(struct Transfer *);
int compare(const struct Transfer *);
int finish(const struct Transfer *);
