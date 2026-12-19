// N3096 6.6, 6.7 and 6.7.10. Only the outer commas separate declarators.
static int left = 0 ? sizeof(1, 2) : 13, middle = _Generic(1, int: 17, default: 0), right = 12;

int main(void) {
    if (left != 13 || middle != 17 || right != 12) return 1;
    middle = 5;
    return left + middle + right != 30;
}
