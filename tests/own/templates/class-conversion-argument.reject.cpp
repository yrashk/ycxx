// #3742: a class template argument converts to a non-class constant parameter by an implicit
// conversion only: an explicit conversion function is not considered
// ([temp.arg.nontype]/1, [expr.const]/12, [over.match.conv]/1).
template <unsigned long I> int get() { return int(I); }
struct Explicit {
  explicit constexpr operator unsigned long() const { return 1; }
};

int explicit_only() { return get<Explicit{}>(); } //! error

int main() { return 0; }
