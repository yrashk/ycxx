// N3096 6.2.7 and 6.9. The complete definition is private to this translation unit.
struct Ticket { int number; int increment; };
int relay(struct Ticket *);

int inspect(struct Ticket *p)
{
    p->number = p->number + p->increment;
    return p->number;
}

int issue(int n)
{
    struct Ticket value = {n, 7};
    int result = relay(&value);
    if (value.number != result) return 0;
    return result;
}
