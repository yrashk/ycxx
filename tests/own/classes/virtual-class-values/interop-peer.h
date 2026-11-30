// Shared by interop.run.cpp (ycxx) and interop-peer.cpp (Clang).
struct Big { int a, b, c, d, e; };  // over 16 bytes: returned through the result address
struct Pair { int v; long w; };     // trivially copyable: passed and returned in registers
struct Counted {                    // nontrivial for calls: passed and returned by address
  int v;
  explicit Counted(int x);
  Counted(const Counted& o);
  ~Counted();
};
extern int copies, destroyed;

struct A {
  int x = 1;
  virtual int fa();
  virtual ~A();
};
struct B {
  int y = 2;
  virtual Big make(int k);
  virtual Pair pair(int k);
  virtual Counted wrap(Counted c, Pair p, int k);
  virtual ~B();
};
// B is a secondary base: calls through B reach C's overriders by this-adjusting entries.
struct C : A, B {
  int z = 3;
  Big make(int k) override;
  Pair pair(int k) override;
  Counted wrap(Counted c, Pair p, int k) override;
};
// Defined by the peer, with B secondary as in C.
struct D : A, B {
  int u = 4;
  Big make(int k) override;
  Pair pair(int k) override;
  Counted wrap(Counted c, Pair p, int k) override;
};

int sum(const Big& b);
int use(B& b, int k);       // ycxx's virtual calls
int peer_use(B& b, int k);  // the same calls compiled by Clang
B* peer_make_d();
void peer_delete(B* b);
