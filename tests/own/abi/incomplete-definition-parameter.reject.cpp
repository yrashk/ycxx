// [dcl.fct.def.general]/2: the type of a parameter or the return type of a function definition
// shall not be an incomplete class type in its body (#2165).
struct Incomplete;
void parameter(Incomplete) {}  //! error
Incomplete result() {}  //! error
void declaration_only(Incomplete);
int main() { return 0; }
