// N3220 6.5.4.2. An unevaluated controller still requires an addressable object.
struct Entry { unsigned int mark : 3; };
int bad(void) {
    return _Generic(&((struct Entry *)0)->mark, unsigned int *: 1, default: 0);
}
//! error[ycxx]@4:43
//! error[gcc]@4:21
//! error[clang]@4:21
