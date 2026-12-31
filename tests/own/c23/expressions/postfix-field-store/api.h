struct Writer {
    unsigned char *cursor;
    int guard;
    int *word;
};

void emit(struct Writer *, int);
void replace_word(struct Writer *, int);
void emit_word(struct Writer *, int);
void skip_byte(struct Writer *);
