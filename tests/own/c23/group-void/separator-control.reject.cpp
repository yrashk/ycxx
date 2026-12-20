// [expr.call]. Parentheses around a void call do not provide a first argument value.
void tick();
int combine(int a, int b);
int check() {
    return combine(((tick())), 2); //! error
}
