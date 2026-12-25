// [class.mem]. Unit is incomplete at the declaration of the non-static data member.
struct Unit;
struct Pack {
    struct Unit item; //! error:17
};
struct Unit { int count; };
