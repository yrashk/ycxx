// [expr.cond] preserves the value category for matching pointer lvalues.
static bool reset(bool pick, int *p, int *q) {
    (pick ? p : q) = nullptr;
    return (p == nullptr) == pick && (q == nullptr) != pick;
}

int main() {
    int a = 1;
    int b = 2;
    return !reset(true, &a, &b) || !reset(false, &a, &b);
}
