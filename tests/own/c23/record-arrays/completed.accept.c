// N3220 6.7.3.4p4-5 and 6.7.9p3. The element is complete at the member declaration.
typedef struct Sample Reading;
struct Sample { double value; int unit; };
struct Series {
    int count;
    Reading samples[1 + 2];
    short end;
};
