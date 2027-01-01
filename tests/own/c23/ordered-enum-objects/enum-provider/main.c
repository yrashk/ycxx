// N3096 6.2.7, 6.7.2.2p20 and 6.7.6.1. The objects have compatible types across units.
extern int value;
extern int *linkp;
int update(void);

int main(void)
{
    if (value != 0) return 1;
    if (linkp != 0) return 2;
    value = -7;
    linkp = &value;
    int status = update();
    if (status != 0) return status;
    if (value != 19) return 5;
    if (linkp != &value) return 7;
    if (*linkp != 19) return 6;
    return 0;
}
