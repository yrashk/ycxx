// [stmt.expr], [stmt.for], [expr.cond]. Discarded results retain selected effects.
int main() {
    int count = 0;
    int visits = 0;
    0 && ++count;
    !count ? ++count : ++visits;
    if (count != 1 || visits != 0) return 1;
    for (1 || ++count; visits < 2; !visits || ++count, ++visits) {
        if (count != 1) return 2;
    }
    return count != 2;
}
