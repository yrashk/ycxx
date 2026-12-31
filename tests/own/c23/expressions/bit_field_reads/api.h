struct Meter {
    unsigned int code : 5;
    signed int delta : 11;
    unsigned int check : 6;
    unsigned int : 0;
    unsigned int whole : 32;
};

int signed_read(const struct Meter *);
int narrow_math(const struct Meter *);
int wide_math(const struct Meter *);
int local_read(void);
void fill(struct Meter *);
