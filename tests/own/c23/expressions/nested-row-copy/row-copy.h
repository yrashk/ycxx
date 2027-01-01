struct Pair { int x; int y; };

int main(void)
{
    struct Pair source = {11, 13};
    struct Pair rows[2] = {source, 17, 19};
    if (rows[0].x != 11) return 1;
    if (rows[0].y != 13) return 2;
    if (rows[1].x != 17) return 3;
    return rows[1].y != 19;
}
