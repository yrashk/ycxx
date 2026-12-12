// A variable template of one scoped enumeration does not convert to a non-type parameter of
// another ([temp.arg.nontype]/1, [dcl.enum]/10).
enum class K { off, seq };
enum class L { off, seq };
template <class T> constexpr K kind = K::seq;
template <L l> struct D {};
template <class T> struct F { D<kind<T>> d; }; //! error
F<int> f;
