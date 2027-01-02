// N3096 6.7.10 and [dcl.init.aggr]. Each Pair fills a complete first child.
struct Pair { int x; int y; };
struct Row { struct Pair key; int extra; };
struct Box { struct Row row; int end; };
struct Pair seed = { -37, 83 };
int main(void)
{
    struct Pair local = { 43, -59 };
    struct Row rows[2] = { seed, 11, local };
    struct Box linked = { seed, 23 };
    struct Box automatic = { local, 29 };
    if (rows[0].key.x != -37 || rows[0].key.y != 83) return 1;
    if (rows[0].extra != 11 || rows[1].extra != 0) return 2;
    if (rows[1].key.x != 43 || rows[1].key.y != -59) return 3;
    if (linked.row.key.x != -37 || linked.row.key.y != 83) return 4;
    if (linked.row.extra != 23 || linked.end != 0) return 5;
    if (automatic.row.key.x != 43 || automatic.row.key.y != -59) return 6;
    if (automatic.row.extra != 29 || automatic.end != 0) return 7;
    return 0;
}
