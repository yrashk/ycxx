// [temp.param]/16, [temp.constr.decl]
// An explicit kind that the requires-clause over the defaulted parameters rejects (#1779).
template <class S, class I> concept sized_sentinel_for = sizeof(S) == sizeof(I);
enum class subrange_kind : bool { unsized, sized };
template <class I, class S = I, subrange_kind K = sized_sentinel_for<S, I> ? subrange_kind::sized : subrange_kind::unsized>
  requires(K == subrange_kind::sized || !sized_sentinel_for<S, I>)
class subrange {};
subrange<int, int, subrange_kind::unsized>* bad; //! error
