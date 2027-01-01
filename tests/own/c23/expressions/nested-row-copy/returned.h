struct Pair { int x; int y; };
static int calls;

struct Pair produce(void)
{
    struct Pair result = {31, 37};
    calls++;
    return result;
}

int main(void)
{
    struct Pair rows[2] = {produce(), 41, 43};
    if (calls != 1) return 1;
    if (rows[0].x != 31) return 2;
    if (rows[0].y != 37) return 3;
    if (rows[1].x != 41) return 4;
    return rows[1].y != 43;
}
