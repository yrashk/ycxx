// PEER: provider.cpp
// N3096 6.7.6.3 and 6.9.1. Computed minima do not add a calling convention argument.
int select_value(const int a[static 1 + 2], int index);
int select_value(const int *a, int index);

int main(void) {
    int values[] = {3, 5, 7};
    return select_value(values, 2) != 7;
}
