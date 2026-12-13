// Classes shared by typeid-interop.run.cpp (ycxx) and typeid-interop-peer.cpp (Clang).
struct Shared { int value; };       // no key function: a weak descriptor in each object
template <class T> struct Box { T value; };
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

extern "C" {
const void* peer_type_shared();
const void* peer_type_box();
const void* peer_type_int();
const void* peer_type_pointer();
const void* peer_type_root();
const void* peer_type_local();
const void* peer_dynamic(const Root& object);
Root* peer_make_remote();
void peer_destroy(Root* object);
}
