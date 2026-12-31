struct View {
    int tag;
    const int *words;
    unsigned char *bytes;
};

int word_at(const struct View *, int);
int byte_at(struct View *, int);
const int *word_address(const struct View *, int);
