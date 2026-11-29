// #1595: [temp.expl.spec]/7:
// Taking the address of an undefined variable template specialization triggers implicit
// instantiation, so a subsequent explicit specialization is ill-formed.

template <class T>
extern const int w;
constexpr const int* p = &w<int>;
template <>
constexpr int w<int> = 5;  //! error
