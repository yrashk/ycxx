// [over.ics.rank] and [expr.static.cast]. Preserve cv and category independently.
// EXIT: 0
struct Item {};
int pick(Item&) { return 1; }
int pick(const Item&) { return 2; }
int pick(const Item&&) { return 3; }
int main() {
    Item item;
    if (pick(item) != 1) return 1;
    if (pick(static_cast<const Item&>(item)) != 2) return 2;
    if (pick((const Item&)item) != 2) return 3;
    if (pick(static_cast<const Item&>(Item{})) != 2) return 4;
    return pick(static_cast<const Item&&>(item)) != 3;
}
