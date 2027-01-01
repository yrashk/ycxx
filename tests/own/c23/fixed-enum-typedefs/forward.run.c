// N3096 6.7.2.2p6-7, 6.7.2.3 and 6.7.8.
// EXIT: 0
enum Level : short;
typedef enum Level : short { Low = -7, High = 13 } Reading;
Reading echo(enum Level value) { return value; }
int main(void)
{
    if (echo(Low) != -7) return 1;
    return echo(High) != 13;
}
