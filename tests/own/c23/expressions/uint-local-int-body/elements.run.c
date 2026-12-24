// N3220 6.3.1.3, 6.5.3.2 and 6.7.11. The same negative enumerator initializes two different integer types.
// EXIT: 0
enum { Below = -3, Above = 7 };

int main(void)
{
    int sample = Below;
    unsigned int values[2] = {Below, Above};
    if (sample != -3) return 1;
    if (values[0] + 3U != 0U) return 2;
    return values[1] != 7U;
}
