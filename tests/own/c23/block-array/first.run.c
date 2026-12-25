// N3096 6.2.2 and 6.9.2. A later file definition supplies the storage.
int main(void) {
    extern int a[2];
    extern int a[1 + 1];
    if (sizeof a != 2 * sizeof(int)) return 1;
    a[0] += a[1];
    return a[0] != 11;
}

int a[2] = {4, 7};
