int struct_size(void)
{
    struct Link const *p = 0;
    struct Link { int key; int next; };
    if (p) return 0;
    return sizeof(struct Link);
}

int union_size(void)
{
    union Mode volatile *p = 0;
    union Mode { int code; int alias; };
    if (p) return 0;
    return sizeof(union Mode);
}

int main(void)
{
    if (struct_size() != 8) return 1;
    if (union_size() != 4) return 2;
    return 0;
}
