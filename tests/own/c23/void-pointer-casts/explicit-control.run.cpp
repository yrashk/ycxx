// [expr.static.cast]. C++ permits an explicit conversion back to the object pointer.
int main() {
    int value = 17;
    const void *p = (const void *)&value;
    const int *view = static_cast<const int *>(p);
    return view != &value || *view != 17;
}
