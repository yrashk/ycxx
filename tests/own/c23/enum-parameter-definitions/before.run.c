// N3096 6.2.7, 6.7.6.3 and 6.9.1. Calls straddle a definition with the compatible int formal.
// EXIT: 0
enum Delta { Back = -7, Next = 11 };
int echo(enum Delta);
int early(void) { return echo(Back); }
int echo(int value) { return value; }
int main(void)
{
    if (early() != -7) return 1;
    return echo(13) != 13;
}
