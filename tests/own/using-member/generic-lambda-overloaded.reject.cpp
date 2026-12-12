// The tie-breakers that rank a generic lambda's function call operator brought in by a
// using-declaration ([over.match.best.general]/2.4-2.5, [temp.func.order]) leave a call
// ambiguous when neither template is more specialized. (#3761)
template <class... Ts> struct OV : Ts... { using Ts::operator()...; };
int use() {
  OV same{[](auto) { return 1; }, [](auto) { return 2; }};
  OV crossed{[](auto, int) { return 1; }, [](int, auto) { return 2; }};
  return same(1)        //! error
         + crossed(1, 1);  //! error
}
int main() { return 0; }
