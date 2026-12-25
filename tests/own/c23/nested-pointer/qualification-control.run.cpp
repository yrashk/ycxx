// [conv.qual]. The intervening const allows this qualification conversion in C++.
int main() {
    int value = 7;
    int *slot = &value;
    int **p = &slot;
    const int *const *view = p;
    return **view != 7;
}
