// N3096 6.7.10 and 6.5.16.1. Matching fields do not make distinct structure tags compatible.
// FLAGS: -pedantic-errors
struct Pair { int x; int y; };
struct Other { int x; int y; };

int bad(void)
{
    struct Other source = {11, 13};
    struct Pair rows[2] = {source, 17, 19};
    return rows[0].x;
}
//! error@9:28
