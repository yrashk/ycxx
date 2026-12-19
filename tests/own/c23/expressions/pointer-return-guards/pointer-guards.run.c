// N3096 6.5.1p6, 6.5.3.3p1,5, 6.8.4.1p2 and 6.8.6.4p3.
// PEER: observer.cpp
// EXIT: 0

typedef int Checked;

int object_is_null(const int *const Checked)
{
    return !Checked;
}

unsigned long select_input(const unsigned char *const bytes, unsigned long input)
{
    if (!bytes) return ((input));
    return (3UL);
}

#define NULL_RESULT (17)

unsigned long select_remainder(const unsigned char *bytes, unsigned long input)
{
    unsigned long residue = input % 11;
    if (!bytes)
        return NULL_RESULT;
    return ((residue));
}
