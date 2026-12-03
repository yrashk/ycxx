// #310 [meta.rel], [class.mi]: a nonvirtual base of a virtual base is not a virtual base of the
// derived class. GCC 16 says it is (docs/compatibility.toml, virtual-base-trait-nonvirtual-ancestor).
// XFAIL: gcc reports a nonvirtual base of a virtual base as virtual
struct Parent {};
struct Direct : Parent {};
struct Child : virtual Direct {};
static_assert(__builtin_is_virtual_base_of(Direct, Child));
static_assert(!__builtin_is_virtual_base_of(Parent, Child));
