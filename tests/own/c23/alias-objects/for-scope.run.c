// N3096 6.2.1 and 6.8.5.3. The array in the for declaration hides the outer one.
typedef int Pair[2];

int main(void) {
    Pair cursor = {17, 25};
    int total = 0;
    for (Pair cursor = {0, 3}; cursor[0] < cursor[1]; ++cursor[0])
        total += cursor[0];
    if (total != 3) return 1;
    return cursor[0] + cursor[1] != 42;
}
