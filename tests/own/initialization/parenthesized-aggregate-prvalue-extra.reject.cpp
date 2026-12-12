// [dcl.init.general]/16.6.2.2: more expressions than the aggregate has elements.
struct Pair { int first, second; };
int main() { return Pair(1, 2, 3).first; }  //! error
