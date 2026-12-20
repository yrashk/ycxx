// N3096 6.3.2.3 and 6.7.10. Each declarator supplies its own null pointer constant.
int *first = 0, *second = {(9 - 9),}, *third = nullptr;
static int *const fixed = ((void *)0);
static int value;

int main(void) {
    if (first || second || third || fixed) return 1;
    first = &value;
    *first = 17;
    if (second != nullptr || third != 0 || fixed != nullptr) return 2;
    return value != 17;
}
