export module A;
export template<typename T>
void f(T t) {
  cat(t, t);            // #1
  dog(t, t);            //! error: dog not found at #2 in the textual-header instantiation
}
