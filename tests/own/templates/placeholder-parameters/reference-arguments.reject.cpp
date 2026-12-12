// [temp.arg.nontype], #1401. Constant template arguments with reference type must bind
// directly and designate permitted storage.
template <const int&> struct Typed {};
template <const auto&> struct Deduced {};
template <int&> struct Mutable {};
inline const int fixed = 42;

Typed<42> temporary;                //! error
Deduced<"literal"> literal;         //! error
Mutable<fixed> drops_const;         //! error
void local() {
  int object{};
  Typed<object> local_object;       //! error
}
