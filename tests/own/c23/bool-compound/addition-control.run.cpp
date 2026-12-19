// [expr.add], [conv.bool]. Convert the pointer sum to bool.
static bool add(bool b, const int *p) {
    b = b + p;
    return b;
}

int main() {
    int value = 0;
    return !add(false, &value) || !add(true, &value);
}
