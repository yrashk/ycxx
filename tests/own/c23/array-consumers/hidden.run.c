// N3096 6.2.1 and 6.7.6.3p6. In the body the parameter hides the array alias.
typedef int Row[3];

static int inspect(Row Row) {
    if (sizeof(Row) != 8) return 1;
    return Row[2] != 42;
}

int main(void) {
    int values[] = {0, 1, 42};
    if (inspect(values)) return 1;
    return sizeof(Row) != 12;
}
