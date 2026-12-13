struct Incomplete { static int values[]; };
int before_definition() { return sizeof(Incomplete::values); }  //! error
int Incomplete::values[2];
