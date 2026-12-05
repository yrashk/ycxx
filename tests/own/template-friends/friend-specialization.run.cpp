// #2096: `friend class-key simple-template-id;` befriends one specialization of a class template
// ([class.friend]/3, [dcl.type.elab]/1, [temp.friend]). In a class template it names the
// injected-class-name's specialization in each instantiation (`friend struct hash<vector>;`), and it
// may name a template template parameter's. Elsewhere, it names a class in a declaration.
// EXIT: 0
template <class T> struct hash;
template <class T> class Box;
template <class A> class V {
  int secret = 7;
  friend struct hash<V>;
  friend class Box<V<A>>;
  template <class> friend struct Peek;
};
template <class A> struct hash<V<A>> {
  int operator()(const V<A>& v) const { return v.secret; }
};
template <class T> class Box {
public:
  int open(const T& t) const { return t.secret; }
};
struct W {
  friend struct hash<W>;
private:
  int w = 2;
};
template <> struct hash<W> {
  int operator()(const W& x) const { return x.w; }
};
struct hash<int>* none = nullptr;
int take(struct hash<W> h) { return h(W{}); }
template <template <class> class TT> struct Grant {
  friend struct TT<Grant>;
private:
  int g = 3;
};
template <> struct hash<Grant<hash>> {
  int operator()(const Grant<hash>& x) const { return x.g; }
};
int main() {
  V<int> v;
  V<long> l;
  int r = hash<V<int>>{}(v) + hash<V<long>>{}(l) + Box<V<int>>{}.open(v);  // 21
  r += take(hash<W>{});                                                   // 2
  r += hash<Grant<hash>>{}(Grant<hash>{});                                // 3
  return r - 26 + (none ? 1 : 0);
}
