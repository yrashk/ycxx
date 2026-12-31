struct Window {
    int guard;
    unsigned char *cursor;
    const unsigned char *end;
    int *position;
    unsigned char bytes[5];
};

void attach(struct Window *, unsigned char *, unsigned long, int *);
void use_local(struct Window *);
void clear_window(struct Window *);
