// N3096 6.7.2.3 and 6.5.16.1. Separate tagless definitions in one scope.
void bad(void)
{
    struct {
        struct { int key; } first;
        struct { int key; } second;
    } value;
    value.first.key = 13;
    value.second = value.first;
}
//! error[ycxx]@9:20
//! error[gcc]@9:20
//! error[clang]@9:18
