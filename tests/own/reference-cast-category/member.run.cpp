// [over.match.funcs]. The implicit object parameter sees the cast's qualifiers.
// EXIT: 0
struct Item {
    int read() { return 1; }
    int read() const { return 2; }
};
int main() {
    Item item;
    if (static_cast<const Item&>(item).read() != 2) return 1;
    return ((const Item&)item).read() != 2;
}
