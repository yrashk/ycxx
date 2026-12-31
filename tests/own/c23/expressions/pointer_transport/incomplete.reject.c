// N3096 6.7.2.1p3. A pointer to a forward tag is allowed but the object is incomplete.
struct Context;
struct Task {
    struct Context *owner;
    struct Context value;
};
//! error[ycxx]@5:5
//! error[gcc]@5:20
//! error[clang]@5:20
