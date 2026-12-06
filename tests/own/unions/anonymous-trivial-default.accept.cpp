// [class.default.ctor]/2–3: the enclosing class need not initialize an anonymous union variant.
// XFAIL: gcc GCC 16 still deletes the enclosing class's implicit default constructor.
// XFAIL: clang Clang 23 still deletes the enclosing class's implicit default constructor.
struct Deleted {
    Deleted() = delete;
};

struct Holder {
    union {
        int fallback;
        Deleted inactive;
    };
};

void use() {
    Holder object;
    object.fallback = 31;
}
