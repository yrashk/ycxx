// [expr.cond]. A plain integer operand cannot pair with a void call.
void tick();

void check(int flag) {
    flag ? tick() : 1; //! error
}
