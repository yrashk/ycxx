extern "C" {
int void_pointer_size(void);
int int_pointer_size(void);
int unsigned_long_pointer_size(void);
}

int main(void)
{
    if (void_pointer_size() != sizeof(void *))
        return 1;
    if (int_pointer_size() != sizeof(int *))
        return 2;
    if (unsigned_long_pointer_size() != sizeof(unsigned long *))
        return 3;
    return 0;
}
