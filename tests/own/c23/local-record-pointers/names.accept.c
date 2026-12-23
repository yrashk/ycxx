// N3096 6.2.1 and 6.2.3. Hiding the ordinary typedef leaves the tag visible.
struct Item { int value; };
typedef int Item;
int measure(int amount) {
    struct Item *Item;
    struct Item *later;
    int saved = amount;
    return saved;
}
