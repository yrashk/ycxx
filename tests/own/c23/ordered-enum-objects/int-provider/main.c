// N3096 6.2.7, 6.7.2.2p20 and 6.7.6.1. The objects have compatible types across units.
enum E : int { Low = -7, High = 19 };
extern enum E value;
extern enum E *linkp;
int update(void);

int main(void)
{
    if (value != 0) return 11;
    if (linkp != 0) return 12;
    value = Low;
    linkp = &value;
    int status = update();
    if (status != 0) return status;
    if (value != High) return 15;
    if (linkp != &value) return 17;
    if (*linkp != High) return 16;
    return 0;
}
