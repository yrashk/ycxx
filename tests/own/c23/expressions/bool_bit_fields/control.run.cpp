// [conv.bool], [conv.prom] and [expr.ass]. Use ordinary bool members.
// EXIT: 0
struct Switches {
    bool guard;
    bool active;
    bool armed;
    bool sticky;
};

int promoted(const Switches& row) {
    static_assert(__is_same(decltype(+row.active), int));
    return +row.active + 2 * +row.armed + 4 * +row.sticky;
}

void change(Switches& row, int active, int armed) {
    row.active = active;
    row.armed = armed;
}

int main() {
    Switches row{true, false, true, true};
    if (promoted(row) != 6) return 1;
    change(row, 42, 0);
    if (!row.active || row.armed || promoted(row) != 5) return 2;
    change(row, -8, 256);
    if (!row.active || !row.armed || promoted(row) != 7) return 3;
    change(row, 0, -62);
    if (row.active || !row.armed || promoted(row) != 6) return 4;
    return !row.guard || !row.sticky;
}
