// #1154 [temp.inst], Itanium C++ ABI §2.5.2: a class template specialization with two dynamic
// bases gets weak primary and secondary tables and weak this-adjusting entries where it is
// constructed; an implicit `this` call to the secondary base's function converts `this` to it.
// EXIT: 0

struct Reader { virtual int read() { return 1; } virtual ~Reader() {} int r = 1; };
struct Writer { virtual int write(int v) { return v; } virtual ~Writer() {} int w = 2; };

template <class T> struct Stream : Reader, Writer {
  T state{};
  int write(int v) override { state = T(v); return v * 2; }
  int read() override { return int(state) + w; }
  int round_trip(int v) { return write(v) + read(); }  // `this` to Writer for the virtual call
  int inherited() { return Writer::write(5) + Reader::read(); }
};

int via_writer(Writer& w, int v) { return w.write(v); }
int via_reader(Reader* r) { return r->read(); }

int main() {
  Stream<long> s;
  if (via_writer(s, 7) != 14 || s.state != 7 || via_reader(&s) != 9) return 1;
  if (s.round_trip(3) != 6 + 5) return 2;
  if (s.inherited() != 5 + 1) return 3;
  Stream<int> i;
  Writer* w = &i;
  if (w->write(4) != 8) return 4;
  Stream<int>* back = static_cast<Stream<int>*>(w);
  if (back != &i || back->read() != 6) return 5;
  return 0;
}
