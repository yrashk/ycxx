// PEER: provider.cpp
// N3096 6.7.6.3. Pass the same rows through C++ and back to C.
int exchange(int rows[][2]);

int overwrite(int rows[3][2]) {
    rows[2][1] = 17;
    return rows[1][0];
}

int main(void) {
    int data[3][2] = {{1}, {3}, {5}};
    if (exchange(data) != 11) return 1;
    return data[2][1] != 17 || data[1][0] != 11;
}
