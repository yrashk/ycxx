int main(void) {
    struct Expr e = {{1}, Low, Down, 99};
    if (via_arrow(&e) != 11 || via_dot(&e) != 11 || selected(&e)) return 1;
    if (direction(&e) != -1 || signed_half(&e) != -1) return 2;
    if (shifted_half(&e) != LOW_RESULT) return 3;
    e.op = High;
    e.delta = Up;
    if (via_arrow(&e) != 22 || via_dot(&e) != 22 || !selected(&e)) return 4;
    if (direction(&e) != 1 || signed_half(&e) != 2 || shifted_half(&e) != 20) return 5;
    e.op = Other;
    e.delta = Flat;
    if (via_arrow(&e) != 33 || via_dot(&e) != 33 || selected(&e)) return 6;
    if (direction(&e) != 0 || signed_half(&e) != 0 || shifted_half(&e) != 3) return 7;
    return e.pad[0] != 1 || e.tail != 99;
}
