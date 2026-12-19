extern "C" {
int object_is_null(const int *);
unsigned long select_input(const unsigned char *, unsigned long);
unsigned long select_remainder(const unsigned char *, unsigned long);
}

int main()
{
    const int zero = 0;
    const unsigned char byte = 0;
    const unsigned long high = (~0UL / 2UL) + 1UL;

    if (object_is_null(nullptr) != 1 || object_is_null(&zero) != 0)
        return 1;
    if (select_input(nullptr, high) != high || select_input(&byte, high) != 3UL)
        return 2;
    if (select_remainder(nullptr, high) != 17UL ||
        select_remainder(&byte, high) != high % 11UL ||
        select_remainder(&byte, 22UL) != 0UL)
        return 3;
    return 0;
}
