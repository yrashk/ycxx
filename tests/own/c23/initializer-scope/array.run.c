// N3096 6.5.3.4 and 6.7.10p5. The element type is complete even before the bound.
extern int a[];
int element_size = sizeof a[0];
int a[3] = {7, 11, 17};
int count = sizeof a / sizeof a[0];

int main(void) {
    if (element_size != sizeof(int) || count != 3) return 1;
    return a[count - 1] != 17;
}
