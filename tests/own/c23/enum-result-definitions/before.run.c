// N3096 6.2.7 and 6.9.1. A prior call sees the enum result before the integer definition.
// EXIT: 0
enum Delta { Back = -7, Next = 11 };
enum Delta echo(int);
int early(void) { return echo(Back); }
int echo(int value) { return value; }
int main(void)
{
    if (early() != -7) return 1;
    return echo(11) != 11;
}
