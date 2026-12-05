// #285. Each binding's type is std::tuple_element<i, E>::type ([dcl.struct.bind]/4).
using size_t = decltype(sizeof 0);
namespace std {
template <class T> struct tuple_size;
template <size_t I, class T> struct tuple_element {};
}
namespace geo {
struct Span {
  int begin, end;
};
template <size_t I> int& get(Span& span) { return I == 0 ? span.begin : span.end; }
}
namespace std {
template <> struct tuple_size<geo::Span> { static constexpr size_t value = 2; };
}

void bind(geo::Span& span) {
  auto& [begin, end] = span; //! error
}
