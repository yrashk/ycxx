// N3096 6.2.7 and 6.7.2.2. Only the caller sees the fixed enum tag.
enum Code : int { Back = -7, Next = 11 };
enum Code echo(enum Code);
int main(void)
{
    if (echo(Back) != -7) return 1;
    return echo(Next) != 11;
}
