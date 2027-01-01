// N3096 6.5.16.1 and 6.7.2.3. Two tagless definitions declare distinct types.
int bad(int n)
{
    struct { int x; int y; } a = {n, 3};
    struct { int x; int y; } b = {7, 11};
    b = a;
    return b.x + b.y;
}
//! error[ycxx]@6:9
//! error[gcc]@6:9
//! error[clang]@6:7
