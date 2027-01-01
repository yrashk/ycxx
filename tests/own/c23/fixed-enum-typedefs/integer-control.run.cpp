// [dcl.enum] and [dcl.typedef].
// EXIT: 0
typedef enum Level : int { Low = -7, High = 13 } Reading;
Reading echo(enum Level value) { return value; }
int main(void)
{
    if (echo(Low) != -7) return 1;
    return echo(High) != 13;
}
