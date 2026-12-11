// [class.prop]/1: __is_trivially_copyable evaluates to false when a class (or a subobject)
// has an unconstrained non-trivial destructor, even if copy/move operations are constrained.
template <bool B>
struct UniqueLike {
  int* ptr = nullptr;
  UniqueLike() = default;
  UniqueLike(const UniqueLike&) = delete;
  UniqueLike& operator=(const UniqueLike&) = delete;
  UniqueLike(UniqueLike&&) requires B = default;
  UniqueLike& operator=(UniqueLike&&) requires B = default;
  ~UniqueLike() {}
};

struct TimeZoneLike {
  UniqueLike<true> data;
  TimeZoneLike(TimeZoneLike&&) = default;
  TimeZoneLike& operator=(TimeZoneLike&&) = default;
};

template <bool B>
struct NonTrivialCopyWithConstrainedMove {
  NonTrivialCopyWithConstrainedMove(const NonTrivialCopyWithConstrainedMove&) {}
  NonTrivialCopyWithConstrainedMove(NonTrivialCopyWithConstrainedMove&&) requires B = default;
};

static_assert(!__is_trivially_copyable(UniqueLike<true>));
static_assert(!__is_trivially_copyable(UniqueLike<false>));
static_assert(!__is_trivially_copyable(TimeZoneLike));
static_assert(!__is_trivially_copyable(NonTrivialCopyWithConstrainedMove<true>));
