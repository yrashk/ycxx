// N3096 6.5.2.3. Unevaluated member access still requires a declared field.
struct Node { struct Node *next; };
int bad(void) {
    return _Generic(((struct Node *)0)->prev, struct Node *: 1);
}
//! error[ycxx]@4:41
//! error[gcc]@4:39
//! error[clang]@4:41
