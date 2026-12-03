// [meta.unary.prop], [over.ass]: overload resolution picks the assignment operator, implicit,
// defaulted or written, and the nothrow trait reads its exception specification, and that
// of the destructor of a class prvalue it returns ([expr.unary.noexcept]).
struct Implicit { int x; };
struct Written {
  Written& operator=(const Written&) noexcept;
  Written& operator=(Written&&);
};
struct Deleted {
  Deleted& operator=(const Deleted&) = delete;
};
struct LvalueOnly {
  LvalueOnly& operator=(const LvalueOnly&) & noexcept;
};
struct Result { ~Result() noexcept(false); };
struct ByValue {
  Result operator=(int) noexcept;
};
struct Private {
private:
  Private& operator=(const Private&);
};
static_assert(__is_nothrow_assignable(Implicit&, const Implicit&));
static_assert(__is_nothrow_assignable(Implicit&, Implicit&&));
static_assert(__is_assignable(Implicit, const Implicit&));
static_assert(!__is_assignable(const Implicit&, const Implicit&));
static_assert(__is_nothrow_assignable(Written&, const Written&));
static_assert(__is_assignable(Written&, Written&&));
static_assert(!__is_nothrow_assignable(Written&, Written&&));
static_assert(!__is_assignable(Deleted&, const Deleted&));
static_assert(!__is_nothrow_assignable(Deleted&, const Deleted&));
static_assert(__is_nothrow_assignable(LvalueOnly&, const LvalueOnly&));
static_assert(!__is_assignable(LvalueOnly, const LvalueOnly&));
static_assert(__is_assignable(ByValue&, int));
static_assert(!__is_nothrow_assignable(ByValue&, int));
static_assert(!__is_assignable(Private&, const Private&));
