// [class.mem.general]. The union must already be complete.
union Value;
struct Expr {
    union Value value; //! error:17
};
union Value { int number; };
