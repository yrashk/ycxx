// Classes shared by dynamic-cast-interop.run.cpp (ycxx) and dynamic-cast-interop-peer.cpp (Clang).
struct Root {                       // key function in the peer
  virtual ~Root();
  virtual int id() const;
};
struct Local : Root {               // key function in the test
  int id() const override;
};
struct Remote : Root {              // key function in the peer
  int id() const override;
};
struct Side { virtual ~Side() = default; int tag = 5; };  // no key function
struct Both : Side, Root {          // key function in the peer
  int id() const override;
};

extern "C" {
Root* peer_make_remote();
Root* peer_make_both();
void peer_destroy(Root* object);
const Local* peer_as_local(const Root& object);
}
