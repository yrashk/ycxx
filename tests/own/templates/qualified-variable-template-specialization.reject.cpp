// #1854: a qualified explicit specialization of a variable template is declared from a scope that
// encloses the template's namespace ([temp.expl.spec]/2, [dcl.meaning.general]/2.3), and names a
// variable template.
namespace r { template <class T> constexpr bool eb = false; constexpr int plain = 0; }
namespace q {
template <> constexpr bool r::eb<int> = true; //! error
}
template <> constexpr int r::plain<int> = 1; //! error
int main() { return r::eb<char>; }
