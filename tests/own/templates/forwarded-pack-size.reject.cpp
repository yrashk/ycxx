// [temp.deduct.decl], [temp.deduct.type], #3002. The pack size does not deduce its
// elements, and the instantiated parameter type still has to match the declaration.
template <unsigned N> struct Size {};
template <class... T> using Extent = Size<sizeof...(T)>;
template <class... T> int sized(Extent<T...>) { return sizeof...(T); }
template int sized<int, short>(Size<1>); //! error
