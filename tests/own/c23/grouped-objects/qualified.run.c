// N3096 6.7.6.1. The pointer in the middle is const, while its target is writable.
int main(void) {
    int value = 3;
    int other = 5;
    int (*const (p)) = &value;
    int (*const *view) = &p;
    int (*const (q)) = &other;
    **view = 7;
    view = &q;
    **view = 11;
    return value != 7 || other != 11;
}
