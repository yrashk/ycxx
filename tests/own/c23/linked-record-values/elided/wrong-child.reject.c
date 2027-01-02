// N3096 6.7.10. A different tag cannot initialize the first record child.
struct Pair { int x; int y; };
struct Twin { int x; int y; };
struct Row { struct Pair key; int extra; };
struct Twin seed = { 7, 11 };
int bad(void)
{
    struct Row rows[1] = { seed, 13 };
    return rows[0].extra;
}
//! error@8:28
