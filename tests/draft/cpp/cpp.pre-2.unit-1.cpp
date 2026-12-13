using module = int;
module i;               //! error: cannot introduce a module here
int foo() {
  return i; //! error: i is undeclared
}
