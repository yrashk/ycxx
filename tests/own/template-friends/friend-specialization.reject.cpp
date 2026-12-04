// #2096: a friend specialization grants access to that specialization only ([class.friend]/2).
// Its class-key agrees with the template's ([dcl.type.elab]/4), and an alias template cannot
// follow a class-key.
template <class T> struct hash;
template <class T> union U;
template <class T> using Alias = hash<T>;
template <class A> class V {
  int secret = 7;
  friend struct hash<V>;
};
template <class A> struct hash<V<A>> {
  int operator()(const V<A>& v) const { return v.secret; }
};
template <> struct hash<int> {
  int operator()(const V<int>& v) const { return v.secret; } //! error
};
struct X { friend union hash<X>; }; //! error
struct Y { friend struct U<Y>; }; //! error
struct Z { friend struct Alias<Z>; }; //! error
int main() { return hash<V<int>>{}(V<int>{}) + hash<int>{}(V<int>{}); }
