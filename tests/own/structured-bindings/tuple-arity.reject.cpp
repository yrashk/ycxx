// #285. A tuple-like type takes as many names as std::tuple_size<E>::value ([dcl.struct.bind]/4).
using size_t = decltype(sizeof 0);
namespace std {
template <class T> struct tuple_size;
template <size_t I, class T> struct tuple_element;
}
struct Span {
  int begin, end;
};
namespace std {
template <> struct tuple_size<Span> { static constexpr size_t value = 3; };
}

void bind(Span& span) {
  auto& [begin, end] = span; //! error
}
