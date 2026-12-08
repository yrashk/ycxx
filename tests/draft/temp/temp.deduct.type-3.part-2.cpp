template <class T, class U> void f(T (*)(T, U, U));

int g1(int, float, float);
char g2(int, float, float);
int g3(int, char, float);

void r() {
  f(g1);            // OK, T is int and U is float
  f(g2);            //! error: T deduced as both char and int
  f(g3);            //! error: U deduced as both char and float
}
