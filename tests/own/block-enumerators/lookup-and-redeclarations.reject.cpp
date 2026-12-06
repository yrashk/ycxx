// [basic.scope.pdecl], [basic.scope.block], [dcl.enum]
void future_enumerator() {
  enum { first = later, later = 7 };  //! error
}

void preceding_variable() {
  const int taken = 3;
  enum { other = 1, taken = taken };  //! error
}

void preceding_enumerator() {
  enum { taken = 4 };
  int taken = 5;  //! error
}

int after_block() {
  { enum { hidden = 6 }; }
  return hidden;  //! error
}
