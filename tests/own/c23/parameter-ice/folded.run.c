// N3096 6.6. The unselected operand does not contribute to the bound.
static int last(int data[0 ? 1 / 0 : 2 * 2]) {
    return data[3];
}

int main(void) {
    int data[4] = {2, 3, 5, 7};
    return last(data) != 7;
}
