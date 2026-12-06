// #1127 [expr.sizeof]/5: the generic lambda's ordinary argument hides the outer pack.
template <class... Values>
unsigned long count(Values... values) {
  return [](auto values) { return sizeof...(values); }(1ul); //! error
}

int main() { return int(count(1, 'a')); }
