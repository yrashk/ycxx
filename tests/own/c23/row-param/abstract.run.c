// N3096 6.7.6.3. The prototype leaves the parameter name out.
int last(const int (*)[3]);

int last(const int a[][3]) {
    return a[0][2];
}

int main(void) {
    const int row[3] = {3, 5, 7};
    return last(&row) != 7;
}
