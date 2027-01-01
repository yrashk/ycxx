// N3096 6.2.7, 6.7.6.3 and 6.9.1. The definition spells the fixed enum before the int prototype.
// EXIT: 0
enum Mode : int { Idle = 13, Active = 17 };
int echo(enum Mode value) { return value; }
int early(void) { return echo(Active); }
int echo(int);
int main(void)
{
    if (early() != 17) return 1;
    return echo(19) != 19;
}
