// N3096 6.5.16.1 and 6.7.2.1p22. Selecting the named child preserves the global prefix.
// EXIT: 0
struct Record {
    int prefix;
    union {
        struct { int i; int j; };
        struct { long k; long l; } w;
    };
};
struct Record entry;

int main(void)
{
    entry.prefix = 11;
    entry.i = 13;
    if (entry.i != 13) return 1;
    entry.w.k = 17;
    if (entry.w.k != 17) return 2;
    return entry.prefix != 11;
}
