// N3096 6.7.6.3. Outer bracket const fixes the parameter, not the elements.
void write_cell(int a[][3]);

void write_cell(int a[const 2][1 + 2]) {
    a[1][0] = a[0][2];
}

int main(void) {
    int data[2][3] = {{2, 3, 5}, {7, 11, 13}};
    write_cell(data);
    return data[1][0] != 5 || data[1][1] != 11;
}
