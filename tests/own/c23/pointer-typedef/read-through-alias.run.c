// N3220 6.5.4.2, 6.7.7.2 and 6.7.9p3.
typedef signed int Number;
typedef const Number *View;
int read_first(const int *p);

int read_first(View p) {
    return *p;
}

int main(void) {
    int values[] = {17, 42};
    if (read_first(values) != 17)
        return 1;
    if (read_first(values + 1) != 42)
        return 2;
    return 0;
}
