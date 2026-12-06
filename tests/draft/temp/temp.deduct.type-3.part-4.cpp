template<class T> void f(const T*) { }
int* p;
void s() {
  f(p);             // f(const int*)
}
