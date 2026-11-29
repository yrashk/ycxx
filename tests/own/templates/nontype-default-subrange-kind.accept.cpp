// [temp.param]/16, [temp.arg.nontype], [expr.cond], [temp.constr.decl]
// The shape of std::ranges::subrange's head: a defaulted kind chosen by a concept over the
// earlier parameters, checked by the requires-clause (#1779).
template <class S, class I> concept sized_sentinel_for = sizeof(S) == sizeof(I);
enum class subrange_kind : bool { unsized, sized };

template <class I, class S = I, subrange_kind K = sized_sentinel_for<S, I> ? subrange_kind::sized : subrange_kind::unsized>
  requires(K == subrange_kind::sized || !sized_sentinel_for<S, I>)
class subrange {
public:
  static constexpr subrange_kind kind = K;
};

static_assert(subrange<int>::kind == subrange_kind::sized);
static_assert(subrange<int, char>::kind == subrange_kind::unsized);
static_assert(subrange<int, char, subrange_kind::sized>::kind == subrange_kind::sized);
