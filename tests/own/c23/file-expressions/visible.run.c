// N3096 6.6 and 6.7.10. The earlier array has a complete type by the next declarator.
typedef unsigned short Unit;
Unit source[] = {7, 8, 9}, sizes[] = {sizeof source / sizeof source[0], sizeof(Unit)};
static int scalar;
int lengths[3] = {sizeof scalar, sizeof sizes / sizeof(Unit)};

int main(void) {
    if (sizes[0] != 3 || sizes[1] != sizeof(Unit)) return 1;
    return lengths[0] != sizeof(int) || lengths[1] != 2 || lengths[2] != 0;
}
