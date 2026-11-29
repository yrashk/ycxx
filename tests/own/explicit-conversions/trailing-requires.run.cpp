// [dcl.decl.general]/1,4, [over.match.viable]/3, [over.match.conv]/1.1: an explicit conversion
// function of a class template may have a trailing requires-clause; an unsatisfied one leaves
// the other candidate.
template <class T> struct Range {
  T size;
  constexpr explicit operator bool()
    requires requires(T t) { t == 0; }
  {
    return size != 0;
  }
  constexpr explicit operator bool() const
    requires(sizeof(T) > 0)
  {
    return size > 1;
  }
};

int main(int argc, char**) {
  Range<int> mutable_one{argc};
  const Range<int> const_one{argc};
  if (!mutable_one) return 1;  // the non-const overload: size != 0
  if (const_one) return 2;     // the const overload: size > 1
  return 0;
}
