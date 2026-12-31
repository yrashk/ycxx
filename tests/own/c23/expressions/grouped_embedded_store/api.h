struct Count { int guard; int value; };
struct Pair {
    int prefix;
    struct Count first;
    struct Count second;
    int suffix;
};

void set_first(struct Pair *, int);
void clear_second(struct Pair *);
