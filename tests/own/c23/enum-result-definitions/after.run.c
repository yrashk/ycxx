// N3096 6.2.7 and 6.9.1. A later int result follows a fixed enum definition.
// EXIT: 0
enum Mode : int { Idle = 13, Active = 17 };
enum Mode echo(int value) { return value; }
int early(void) { return echo(Active); }
int echo(int);
int main(void)
{
    if (early() != 17) return 1;
    return echo(13) != 13;
}
