// #3717: a braced for-range-initializer deduces std::initializer_list<U>, which must have been
// declared, here by <initializer_list> ([dcl.init.list]/2, [stmt.ranged]/1).
int main() {
  int s = 0;
  for (int x : {1, 2}) s += x; //! error
  return s;
}
