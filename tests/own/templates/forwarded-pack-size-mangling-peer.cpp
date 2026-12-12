template <unsigned N> struct Size {};
template <class... P> using Extent = Size<sizeof...(P)>;
template <unsigned... P> using ValueExtent = Size<sizeof...(P)>;
template <template<class> class... P> using TemplateExtent = Size<sizeof...(P)>;
template <class... P> int forwarded(Extent<P...>) { return sizeof...(P); }
template <class... P> int prepended(Extent<char, P...>) { return sizeof...(P) + 1; }
template <unsigned... P> int constants(ValueExtent<P...>) { return sizeof...(P); }
template <template<class> class... P> int templates(TemplateExtent<P...>) { return sizeof...(P); }
template <class T> struct Wrapper {};

template int forwarded<int, long>(Size<2>);
template int prepended<int, long>(Size<3>);
template int constants<1, 2>(Size<2>);
template int templates<Wrapper>(Size<1>);
