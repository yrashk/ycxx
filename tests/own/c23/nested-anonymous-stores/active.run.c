// N3096 6.7.2.1p22 example 2. Read each value before selecting the other union member.
// EXIT: 0
struct v {
    union {
        struct { int i, j; };
        struct { long k, l; } w;
    };
    int m;
} v1;

int main(void)
{
    v1.i = 2;
    if (v1.i != 2) return 1;
    v1.w.k = 5;
    return v1.w.k != 5;
}
