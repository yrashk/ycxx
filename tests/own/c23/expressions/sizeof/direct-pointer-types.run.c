// N3096 6.2.5, 6.5.3.4 and 6.7.6.1.
// PEER: driver.cpp
// EXIT: 0

int void_pointer_size(void)
{
    return sizeof(void *);
}

int int_pointer_size(void)
{
    return sizeof(int *);
}

int unsigned_long_pointer_size(void)
{
    return sizeof(unsigned long *);
}
