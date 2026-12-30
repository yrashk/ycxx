// [dcl.init.aggr] A nested list may designate direct members in declaration order.
// EXIT: 0
struct Pair {
    int low;
    int high;
};
struct Range {
    Pair pairs[2];
    int limit;
};

Range range = { .pairs = { { .high = 3 }, { .low = 5 } }, .limit = 7 };

int main() {
    if (range.pairs[0].low != 0 || range.pairs[0].high != 3)
        return 1;
    if (range.pairs[1].low != 5 || range.pairs[1].high != 0)
        return 2;
    return range.limit != 7;
}
