int main(void) {
    Entry a = {1, nullptr, nullptr};
    Entry b = {3, nullptr, nullptr};
    Entry c = {2, &a, &b};
    Entry root = {4, &c, nullptr};
    if (walk(&root, 7) != 71234 || walk(nullptr, 8) != 8) return 1;
    expected = &b;
    if (!select_right(&c) || select_right(&root)) return 2;
    expected = nullptr;
    if (!select_right(&root)) return 3;
    if (select_left(&c, 5) != 6 || a.key != 6 || c.left != &a) return 4;
    if (select_left(&b, 9) != -1 || b.left != nullptr) return 5;
    if (local(-7) != 12 || calls != 6) return 6;
    if (walk(&root, 0) != 6234) return 7;
    return root.left != &c || c.right != &b || root.right != nullptr;
}
