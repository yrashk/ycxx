extern "C" {
extern int *first;
extern int *second;
extern int *cleared;
extern int *trailing;
extern const int *view;
}

static int mutate()
{
    if (!first || !second || !cleared || !trailing || !view) return 1;
    if (first == second || *first != 17 || *second != 17) return 2;
    if (*cleared || *trailing != -23 || *view != 29) return 3;
    *first = 31;
    *second = 37;
    *cleared = 41;
    *trailing = 43;
    return 0;
}

int main()
{
    int *saved = first;
    if (mutate()) return 1;
    if (saved != first || *saved != 31 || *second != 37) return 2;
    return *cleared != 41 || *trailing != 43 || *view != 29;
}
