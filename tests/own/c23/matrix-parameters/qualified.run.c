// N3096 6.3.2.1 and 6.7.6.3. A mutable matrix can supply const rows.
int read_last(const int a[2][3]) {
    return a[1][2];
}

int main(void) {
    int a[2][3] = {{1}, {2, 3, 4}};
    return read_last(a) != 4;
}
