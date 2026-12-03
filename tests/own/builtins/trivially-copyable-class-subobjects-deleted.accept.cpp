// #1934: a member whose copy and move operations are all deleted deletes the containing class's,
// which then has no eligible copy or move operation ([class.prop]/1, [class.copy.ctor]/10,
// [class.copy.assign]/7).
// XFAIL: clang,gcc Both peer builtins report true for classes with no eligible operations.
struct NoMove { int v; NoMove(NoMove&&) = delete; };
struct HoldsNoMove { NoMove c; };
static_assert(!__is_trivially_copyable(HoldsNoMove));
struct DefaultedNoMove { NoMove c; DefaultedNoMove(DefaultedNoMove&&) = default; };
static_assert(!__is_trivially_copyable(DefaultedNoMove));
