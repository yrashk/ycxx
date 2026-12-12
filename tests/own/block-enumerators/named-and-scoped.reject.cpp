// [dcl.enum], [basic.scope.block], [basic.scope.enum]
int scoped_enumerator_outside() {
  enum class Mode { off, on };
  return off;  //! error
}

void redefined_tag() {
  enum Color { red };
  enum Color { blue };  //! error
}

void unscoped_enumerator_clash() {
  int green = 1;
  enum Color { green };  //! error
}

int after_block() {
  { enum class Hidden { a }; }
  return static_cast<int>(Hidden::a);  //! error
}
