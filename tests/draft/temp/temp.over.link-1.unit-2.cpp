// translation unit 2:
template<class T>
  void f(T);
void h(int* p) {
  f(p); // calls f<int*>(int*)
}
extern int second;
template<class T> void f(T) { ++second; }
