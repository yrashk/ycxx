// N3096 6.2.7 and 6.9.2. The repeated declarations define two null pointer objects.
extern int **first;
int **first;
static int **second;
extern int **second;
int **first;
static int *slot;
static int value;

int main(void) {
    if (first || second || slot) return 1;
    first = &slot;
    second = first;
    *second = &value;
    **first = 17;
    if (slot != &value || value != 17) return 2;
    first = nullptr;
    return second != &slot || first != nullptr;
}
