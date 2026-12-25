// [expr.static.cast], [expr.const.cast]. The original int is writable.
int main() {
    int value = 11;
    const void *opaque = &value;
    const int *view = static_cast<const int *>(opaque);
    int *p = const_cast<int *>(view);
    *p = 17;
    return value != 17 || view != &value;
}
