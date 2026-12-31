struct Buffer {
    unsigned char *data;
    unsigned long length;
};

void prepare(struct Buffer *, unsigned long);
void *allocate(unsigned long);
int inspect(struct Buffer *, int);
int null_left(unsigned long);
int null_right(unsigned long);
