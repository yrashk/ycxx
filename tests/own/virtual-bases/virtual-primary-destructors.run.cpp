// EXIT: 0
// [class.cdtor], [class.dtor], Itanium C++ ABI §2.5.2 and §2.6.
int destroyed = 0;
struct Root {
  virtual ~Root() { destroyed = destroyed * 10 + 1; }
  virtual int value() { return 0; }
};
struct Left : virtual Root {
  int own = 27;
  ~Left() override { destroyed = destroyed * 10 + 2; }
  int value() override { return own; }
};
struct Right : virtual Root {
  ~Right() override { destroyed = destroyed * 10 + 3; }
};
struct Join : Left, Right {
  ~Join() override { destroyed = destroyed * 10 + 4; }
};
int read(Root& root) { return root.value(); }
int main() {
  int value = 0;
  {
    Join object;
    value = read(object);
  }
  return value == 27 && destroyed == 4321 ? 0 : 1;
}
