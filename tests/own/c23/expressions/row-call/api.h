struct Canvas {
    int label;
    short pixels[4][5];
    int guard;
};

void paint(void *, int, unsigned long);
void mark(short *);
void inspect(const short *);
void send_group(struct Canvas *, int);
int send_bare(struct Canvas *, int);
void send_const(const struct Canvas *, int);
