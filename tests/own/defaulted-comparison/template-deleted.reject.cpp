// #295, [class.eq]/2: a specialization whose member cannot be compared has a deleted defaulted
// `operator==`; using it is an error, while another specialization's works.
struct NoEq {};
template <class T> struct Box {
  T v;
  bool operator==(const Box&) const = default;
};
bool ok(Box<int> a, Box<int> b) { return a == b; }
bool bad(Box<NoEq> a, Box<NoEq> b) {
  return a == b; //! error
}
