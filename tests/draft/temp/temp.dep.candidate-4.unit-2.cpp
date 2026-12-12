export module B;
import A;
export template<typename T, typename U>
void g(T t, U u) {
  f(t);
}
