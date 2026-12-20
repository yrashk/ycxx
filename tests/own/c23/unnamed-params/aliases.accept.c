// N3096 6.7.6.3 and 6.9.1p7. A typedef name can specify the entire parameter.
typedef int Number;
typedef const int *View;
int combine(int, const int *, int);
int combine(Number, View, Number last) {
    return last;
}
