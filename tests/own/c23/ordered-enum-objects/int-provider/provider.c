// N3096 6.9.2. Only this unit defines the two objects.
int value;
int *linkp;

int update(void)
{
    if (linkp != &value) return 13;
    if (value != -7) return 14;
    *linkp = 19;
    return 0;
}
