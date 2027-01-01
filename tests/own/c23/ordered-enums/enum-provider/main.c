// N3096 6.2.7 and 6.7.2.2. The provider's signed enum is compatible with int on these targets.
int echo(int);
int main(void)
{
    if (echo(-7) != -7) return 1;
    return echo(11) != 11;
}
