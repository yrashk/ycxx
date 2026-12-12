// [expr.typeid]/7: std::type_info must be declared, by <typeinfo>, before typeid is used.
struct S {};
bool f() { return &typeid(S) != nullptr; } //! error
