int from_struct(int n)
{
    typedef struct Record Entry;
    struct Record { int value; };
    Entry item = {n};
    return item.value;
}

int from_union(int n)
{
    typedef union State Choice;
    union State { int code; int other; };
    Choice item = {n};
    return item.code;
}

int main(void)
{
    if (from_struct(17) != 17) return 1;
    if (from_union(29) != 29) return 2;
    return 0;
}
