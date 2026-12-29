// N3096 6.5.2.2. The prototype is valid but the parameter must be complete at the call.
struct Block;
typedef int (*Visit)(struct Block);
int bad(Visit visit, struct Block *value) {
    return visit(*value);
}
struct Block { int lane[6]; };
// YCXX flags the callback signature at visit. GCC and Clang point to the argument.
//! error[ycxx]@5:12
//! error[gcc]@5:18
//! error[clang]@5:18
