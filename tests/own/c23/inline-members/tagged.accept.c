// N3220 6.2.3, 6.7.3.2 and 6.7.3.4. A tag and an ordinary name coexist.
struct Meter;
typedef unsigned short Meter;
struct Meter {
    struct { int sample; } low;
    struct { int sample; } high;
    union { int sample; unsigned char raw[4]; } const current;
    Meter sample;
};
