struct Pair { int x; int y; };

int main(void)
{
    struct Pair source[2] = {{11, 13}, {17, 19}};
    struct Pair *p = source;
    struct Pair rows[2] = {*p++, 23, 29};
    if (p != &source[1]) return 1;
    if (rows[0].x != 11) return 2;
    if (rows[0].y != 13) return 3;
    if (rows[1].x != 23) return 4;
    return rows[1].y != 29;
}
