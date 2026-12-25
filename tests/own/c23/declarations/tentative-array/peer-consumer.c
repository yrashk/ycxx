#ifndef ARRAY_NAME
#define ARRAY_NAME rows
#endif

extern int ARRAY_NAME[];

static_assert(sizeof(int) == 4);
static_assert(alignof(int) == 4);

int main(void)
{
    volatile int *const first = &ARRAY_NAME[0];
    if (*first != 0)
        return 1;
    *first = 37;
    return *first != 37;
}
