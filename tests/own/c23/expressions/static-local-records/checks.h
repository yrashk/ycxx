static struct Pair *left;
static struct Pair *right;

int inspect_first(struct Pair *p)
{
    if (left) return p != left || p->a != 41 || p->b != 3;
    if (p->a != 0 || p->b != 3) return 1;
    left = p;
    p->a = 41;
    return 0;
}

int inspect_second(struct Pair *p)
{
    if (right) return p != right || p->a != 13 || p->b != 53;
    if (p == left || p->a != 13 || p->b != -17) return 1;
    right = p;
    p->b = 53;
    return 0;
}

int main(void)
{
    if (first() || !left) return 1;
    if (second() || !right) return 2;
    if (first()) return 3;
    return second();
}
