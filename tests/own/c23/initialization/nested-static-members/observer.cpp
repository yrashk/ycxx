// The peer lays out the exported C objects independently.
struct Slot {
    unsigned int key;
    int *target;
    int bias;
};

struct Shelf {
    int prefix;
    Slot slots[3];
    int suffix;
};

extern "C" {
    extern int left, right;
    extern Shelf crossing, bounded, changed, replaced, cleared, blank;
}

static bool matches(const Shelf &actual, const Shelf &expected) {
    if (actual.prefix != expected.prefix || actual.suffix != expected.suffix)
        return false;
    for (int i = 0; i < 3; ++i) {
        const auto &a = actual.slots[i];
        const auto &e = expected.slots[i];
        if (a.key != e.key || a.target != e.target || a.bias != e.bias)
            return false;
    }
    return true;
}

extern "C" int observe() {
    if (!matches(crossing, {0, {{}, {~0U, &left, -5}, {16, &right, 17}}, 18}))
        return 1;
    if (!matches(bounded, {20, {{0, nullptr, 21}, {0, &right, 22}, {}}, 29}))
        return 2;
    if (!matches(changed, {0, {{61, &left, 42}, {0, nullptr, 54}, {45, &right, 46}}, 0}))
        return 3;
    if (!matches(replaced, {0, {{}, {70, &right, 71}, {}}, 72}))
        return 4;
    if (!matches(cleared, {0, {{}, {82, &right, 83}, {}}, 0}))
        return 5;
    if (!matches(blank, {}))
        return 6;
    return 0;
}
