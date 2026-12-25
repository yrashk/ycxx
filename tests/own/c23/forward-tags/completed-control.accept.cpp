// [dcl.type.elab] and [class.mem]. Unit remains complete after the redeclaration.
struct Unit;
struct Unit { int count; };
struct Unit;
struct Pack {
    struct Unit item;
};
