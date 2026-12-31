struct Reading {
    unsigned int code : 5;
    signed int delta : 10;
    unsigned int : 3;
    unsigned int scale : 7;
    int end;
};

int observe(const struct Reading *positional, const struct Reading *empty,
            const struct Reading *designated, const struct Reading *literal);
int submit(unsigned int n, int d);
