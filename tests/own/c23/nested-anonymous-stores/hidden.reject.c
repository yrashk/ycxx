// N3096 6.7.2.1p22 example 2. Only the anonymous structure promotes its fields.
struct v {
    union {
        struct { int i, j; };
        struct { long k, l; } w;
    };
    int m;
} v1;

int main(void)
{
    v1.k = 3;
    return 0;
}
//! error[gcc]@12:7
//! error[clang]@12:8
//! error[ycxx]@12:8
