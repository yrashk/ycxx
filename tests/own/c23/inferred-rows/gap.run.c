// N3096 6.7.10. A later lower index does not shrink the inferred extent.
extern const int data[][3];
const int data[][3] = {[3] = {7}, [1] = {2, 4}};

int main(void) {
    if (sizeof data != 4 * sizeof data[0]) return 1;
    if (data[0][2] || data[1][1] != 4 || data[2][0]) return 2;
    return data[3][0] != 7 || data[3][2];
}
