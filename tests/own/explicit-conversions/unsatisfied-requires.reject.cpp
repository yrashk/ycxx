// [over.match.viable]/3, [over.match.conv]/1.1: an explicit conversion function whose trailing
// requires-clause is not satisfied is no candidate.
template <class T> struct Box {
  T v;
  explicit operator bool() const
    requires(sizeof(T) > 100)
  {
    return true;
  }
};

bool test(Box<int> b) {
  return b ? true : false; //! error
}
