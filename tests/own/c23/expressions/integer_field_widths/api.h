typedef signed long Tick;
struct Record {
    int before;
    Tick access;
    long long debt;
    unsigned long long total;
    int after;
};
void stamp(struct Record *, Tick, long long, unsigned long long);
void advance(struct Record *, int);
