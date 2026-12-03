// #1783: only a static data member takes its bound from an initializer; a non-static data
// member's type is complete ([class.mem.general], [dcl.array]/8).
struct A {
  int f[] = {1}; //! error
};
int main() { return 0; }
