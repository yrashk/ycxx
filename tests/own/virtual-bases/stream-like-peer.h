// An ostream-like hierarchy, defined by the peer: a polymorphic virtual base shared by both sides
// of a diamond.
void log(int v);
struct Base {
  long state = 1;
  virtual ~Base();
  virtual int sync();
};
struct Is : virtual Base {
  long gcount = 2;
  Is();
  ~Is() override;
};
struct Os : virtual Base {
  int width = 3;
  Os();
  ~Os() override;
  virtual int put(int c);
};
struct IOs : Is, Os {
  IOs();
  ~IOs() override;
};
// The test's: a user class deriving from one side, as `struct Count : std::ostream` would.
struct Count : Os {
  int n = 0;
  Count();
  ~Count() override;
  int put(int c) override;
  int sync() override;
};
// The peer calls through the bases' tables.
int peer_write(Os& os, int c);
int peer_sync(Base& base);
void peer_destroy(Base* base);
Count* peer_make_count();
