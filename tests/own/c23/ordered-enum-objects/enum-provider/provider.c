// N3096 6.9.2. Only this unit defines the two objects.
enum E : int { Low = -7, High = 19 };
enum E value;
enum E *linkp;

int update(void)
{
    if (linkp != &value) return 3;
    if (value != Low) return 4;
    *linkp = High;
    return 0;
}
