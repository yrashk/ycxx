// N3096 6.7.10. Designators select a plane and then one row within it.
int main(void) {
    char labels[2][3][4] = {{"one", "two"}, [1] = {[1] = "red", "fox"}};
    if (labels[0][1][2] != 'o' || labels[0][2][0] || labels[1][0][0]) return 1;
    return labels[1][1][0] != 'r' || labels[1][2][2] != 'x' || labels[1][2][3];
}
