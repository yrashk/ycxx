// N3096 6.7.6.1-2. The two pointer slots and the row pointer have distinct shapes.
int main(void) {
    int a[2] = {3, 7};
    int *slots[2] = {&a[1], &a[0]}, (*row)[2] = &a;
    if (sizeof slots != 2 * sizeof(int *) || sizeof *row != sizeof a) return 1;
    *slots[0] = 17;
    return (*row)[1] != 17 || *slots[1] != 3;
}
