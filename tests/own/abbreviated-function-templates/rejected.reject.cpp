// Where a placeholder parameter makes no abbreviated function template ([dcl.fct]/22).
template <class T> concept Small = sizeof(T) <= 4;
struct S {
  virtual void v(auto);  //! error
};
void (*pointer)(auto);  //! error
void deduced(decltype(auto) x);  //! error
int small(Small auto x) { return x; }
int use = small(1.0);  //! error
int main() {
  struct local {
    int g(auto x) { return x; }  //! error
  };
}
