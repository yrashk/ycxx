// #2481, [temp.arg.nontype]/1, [temp.deduct.general]/5: a concrete default that the substituted
// parameter type cannot hold, or a parameter type that cannot be formed, fails deduction. GCC
// also reports the substitution failure at the parameter, in the candidate's note.
template <bool B, class T = void> struct enable_if {};
template <class T> struct enable_if<true, T> { using type = T; };
template <bool B, class T = void> using enable_if_t = typename enable_if<B, T>::type;
template <class T> inline constexpr bool integral = false;
template <> inline constexpr bool integral<int> = true;

template <class T, enable_if_t<integral<T>, int> = 0> //! error[gcc]
int only_integral(T) { return 1; }
template <class T, T N = 300> //! error[gcc]
T converted(T) { return N; }

int main() {
  only_integral(1.0); //! error
  converted('a'); //! error
  return only_integral(1);
}
