struct Values {
    int before;
    unsigned int word;
    unsigned long wide;
    unsigned short small;
    int after;
};

void adjust(struct Values *, int);
void reduce(struct Values *, int);
void multiply(struct Values *, int);
void divide(struct Values *, int);
void take_remainder(struct Values *, int);
void left(struct Values *, int);
void right(struct Values *, unsigned long);
void mask(struct Values *, int);
void combine(struct Values *, int);
void toggle(struct Values *, int);
