// N3096 6.6 and 6.9.2. Both addresses designate the same zero-initialized object.
int total;
int *first = &total;
extern int total;
static int *second = {(&total),};
int total;

int main(void) {
    if (first != &total || second != first || *first != 0) return 1;
    *second = 11;
    if (*first != 11) return 2;
    first = nullptr;
    return total != 11 || second != &total;
}
