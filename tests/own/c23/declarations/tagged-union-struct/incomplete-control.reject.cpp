// [class.mem.general]. The member object must have a complete type.
struct Pair;
union Value {
    struct Pair pair; //! error
};
