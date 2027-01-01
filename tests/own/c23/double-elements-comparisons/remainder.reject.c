// N3096 6.5.5. Remainder requires two integer operands.
struct Row { double d[2]; };
int bad(struct Row *p)
{
    return p->d[0] % 2;
}
//! error@5:20
