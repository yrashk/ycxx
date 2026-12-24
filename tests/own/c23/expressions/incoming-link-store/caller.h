struct Opaque { int id; };

int main(void) {
    Entry a = {17};
    Entry b = {29};
    Entry *slots[3] = {&a, nullptr, &b};
    const Entry *view = &b;
    Opaque token = {43};
    Opaque *pending;
    if (install(&slots[1], &b) != 1 || slots[1] != &b) return 1;
    if (slots[0] != &a || slots[2] != &b) return 2;
    if (install(&slots[1], &a) != 1 || slots[1] != &a) return 3;
    if (publish(&view, &a) != 2 || view != &a) return 4;
    if (defer(&pending, &token) != 3 || pending != &token) return 5;
    if (clear_entry(&slots[1]) != 4 || slots[1] != nullptr) return 6;
    if (clear_pending(&pending) != 5 || pending != nullptr) return 7;
    if (slots[0] != &a || slots[2] != &b || view != &a) return 8;
    return a.id != 17 || b.id != 29 || token.id != 43;
}
