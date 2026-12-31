struct Buffer {
    int before;
    void *data;
    unsigned char bytes[7];
    int after;
};

void *raw(struct Buffer *);
unsigned char *offset(struct Buffer *, unsigned long);
unsigned char *select_bytes(struct Buffer *, unsigned long, int);
