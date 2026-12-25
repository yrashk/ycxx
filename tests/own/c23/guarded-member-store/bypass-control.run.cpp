// [stmt.if] and [expr.assign]. Only the selected statements access the receiver.
typedef struct Slot { int count; char *text; } Slot;

int revise(Slot *slot, int write) {
    if (write != 0)
        slot->count = 7;
    if (slot != nullptr) {
        slot->text = 0;
    }
    return 23;
}

int main() {
    if (revise(nullptr, 0) != 23) return 1;
    char data[] = "live";
    Slot slot{5, data};
    if (revise(&slot, 0) != 23 || slot.count != 5 || slot.text != nullptr) return 2;
    return revise(&slot, 1) != 23 || slot.count != 7;
}
