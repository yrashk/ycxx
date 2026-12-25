// N3096 6.7.3. The pointer is const and its row is writable.
void copy(int (*)[3], int index);

void copy(int (*const a)[1 + 2], int index) {
    a[1][index] = a[0][index];
}

int main(void) {
    int data[2][3] = {{2, 4, 6}, {1, 3, 5}};
    copy(data, 1);
    return data[1][1] != 4 || data[1][2] != 5;
}
