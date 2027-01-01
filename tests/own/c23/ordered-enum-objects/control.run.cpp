// [dcl.enum] and [basic.link]. Retain the enum type on each declaration in C++.
// EXIT: 0
enum E : int { Low = -7, High = 19 };
extern E value;
extern E *linkp;
int update(void);

E value;
E *linkp;

int update(void)
{
    if (linkp != &value) return 3;
    if (value != Low) return 4;
    *linkp = High;
    return 0;
}

int main(void)
{
    if (value != 0) return 1;
    if (linkp != 0) return 2;
    value = Low;
    linkp = &value;
    int status = update();
    if (status != 0) return status;
    if (value != High) return 5;
    if (linkp != &value) return 7;
    if (*linkp != High) return 6;
    return 0;
}
