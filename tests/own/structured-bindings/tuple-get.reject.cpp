// #285. Without a member get template, get<i>(e) is found by argument-dependent lookup alone
// ([dcl.struct.bind]/4): a get in an unassociated namespace is not a candidate.
using size_t = decltype(sizeof 0);
namespace std {
template <class T> struct tuple_size;
template <size_t I, class T> struct tuple_element;
}
namespace geo {
struct Span {
  int begin, end;
};
}
namespace std {
template <> struct tuple_size<geo::Span> { static constexpr size_t value = 2; };
template <size_t I> struct tuple_element<I, geo::Span> { using type = int; };
}
template <size_t I> int& get(geo::Span& span) { return I == 0 ? span.begin : span.end; }

void bind(geo::Span& span) {
  auto& [begin, end] = span; //! error
}
