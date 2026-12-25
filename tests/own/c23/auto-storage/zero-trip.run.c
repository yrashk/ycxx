// N3096 6.8.5.3p1. Only the initializer executes.
int main(void) {
    unsigned int index;
    for (index = 13u; index < 7u; ++index)
        return 1;
    if (index != 13u)
        return 2;
    return 0;
}
