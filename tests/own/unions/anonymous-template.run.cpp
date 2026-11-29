// #1747: an anonymous union in a class template is a member class of each specialization
// ([class.union.anon], [temp.inst]/3), as in libycxx's basic_string and common_iterator.
template <class C, int N> struct Buf {
  C* p;
  union { unsigned long cap_; C buf_[N]; };
  Buf() : p(buf_) { buf_[0] = C(); }
  bool is_long() const { return p != buf_; }
  void set_long(C* q, unsigned long c) { p = q; this->cap_ = c; }
  unsigned long cap() const { return is_long() ? cap_ : N - 1; }
};
template <class It, class Se> struct Common {
  union { It it_; Se sent_; };
  unsigned char index_;
  Common(It i) : it_(i), index_(0) {}
  Common(Se s, int) : sent_(s), index_(1) {}
  Common(const Common& o) : index_(o.index_) {
    if (index_ == 0) it_ = o.it_;
    else sent_ = o.sent_;
  }
  ~Common() {}
  bool done() const { return index_ == 1 || *it_ == 0; }
};
struct Sentinel { long tag; };
template <class T> struct Named {  // an unnamed union type of a named member, in a template
  union { T a; long b; } u;
};
int main() {
  Buf<char, 16> a;
  if (a.is_long() || a.cap() != 15) return 1;
  char heap[40];
  a.set_long(heap, 39);
  if (!a.is_long() || a.cap() != 39 || a.cap_ != 39) return 2;
  Buf<wchar_t, 4> w;
  if (w.cap() != 3 || sizeof(Buf<wchar_t, 4>) != 24 || sizeof(Buf<char, 16>) != 24) return 3;
  Buf<char, 16>* pa = &a;
  pa->cap_ = 7;
  if (a.cap() != 7) return 4;
  int xs[] = {1, 0};
  Common<int*, Sentinel> c(xs);
  Common<int*, Sentinel> d = c;
  if (c.done() || d.it_ != xs) return 5;
  Common<int*, Sentinel> e(Sentinel{5}, 0);
  Common<int*, Sentinel> f = e;
  if (!f.done() || f.sent_.tag != 5) return 6;
  Named<int> n;
  n.u.a = 2;
  if (n.u.a != 2 || sizeof(Named<char>) != sizeof(long)) return 7;
  return 0;
}
