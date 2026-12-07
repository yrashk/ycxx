// CHECKS: forwarded prepended constants templates
// PEER: forwarded-pack-size-mangling-peer.cpp
// XFAIL: gcc GCC uses sZ for direct forwarding and the Clang peer defines sP symbols.
#include "../coverage-checks.h"

template <unsigned N> struct Size {};
template <class... P> using Extent = Size<sizeof...(P)>;
template <unsigned... P> using ValueExtent = Size<sizeof...(P)>;
template <template<class> class... P> using TemplateExtent = Size<sizeof...(P)>;
template <class... P> int forwarded(Extent<P...>);
template <class... P> int prepended(Extent<char, P...>);
template <unsigned... P> int constants(ValueExtent<P...>);
template <template<class> class... P> int templates(TemplateExtent<P...>);
template <class T> struct Wrapper {};

int main() {
  ycxx_test::Checks<4> checks;
  checks.check("forwarded", forwarded<int, long>(Size<2>{}) == 2);
  checks.check("prepended", prepended<int, long>(Size<3>{}) == 3);
  checks.check("constants", constants<1, 2>(Size<2>{}) == 2);
  checks.check("templates", templates<Wrapper>(Size<1>{}) == 1);
  checks.report();
  return checks.passed() ? 0 : 1;
}
