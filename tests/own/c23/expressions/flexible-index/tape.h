struct Tape {
    int id;
    int data[];
};

struct Bytes {
    int count;
    unsigned char tag;
    unsigned char raw[];
};

int read_word(const struct Tape *p, int i);
int write_word(struct Tape *p, int i, int value);
int read_byte(const struct Bytes *p, int i);
int write_byte(struct Bytes *p, int i, int value);
