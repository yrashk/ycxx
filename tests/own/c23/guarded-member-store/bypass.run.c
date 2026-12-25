// N3096 6.8.4.1p2. Neither false branch may dereference the null receiver.
typedef struct Slot { int count; char *text; } Slot;

int revise(Slot *slot, int write) {
    if (write != 0)
        slot->count = 7;
    if (slot != nullptr) {
        slot->text = 0;
    }
    return 23;
}

int main(void) { return revise(nullptr, 0) != 23; }
