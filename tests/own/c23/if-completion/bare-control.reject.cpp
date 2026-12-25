// [stmt.return]. An integer result requires an operand.
int choose(int flag) {
    if (flag) return 1;
    else return; //! error
}
