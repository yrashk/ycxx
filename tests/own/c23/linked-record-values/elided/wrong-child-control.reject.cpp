// [dcl.init.aggr]. The unrelated Twin cannot initialize the nested child.
struct Pair { int x; int y; };
struct Twin { int x; int y; };
struct Row { struct Pair key; int extra; };
Twin seed = { 7, 11 };
int bad()
{
    Row rows[1] = { seed, 13 };
    return rows[0].extra;
}
//! error@8:21
