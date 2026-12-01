// [class.member.lookup]/6, [expr.ref]/8, [class.mfct.non.static]: one conversion function found
// in two base class subobjects of the same type is called on an ambiguous base.
// XFAIL: gcc GCC 16 accepts the call and converts through one of the subobjects.
struct V { explicit operator bool() const { return true; } };
struct L : V {};
struct R : V {};
struct LR : L, R {};
bool lr(const LR& x) { if (x) return true; return false; } //! error
