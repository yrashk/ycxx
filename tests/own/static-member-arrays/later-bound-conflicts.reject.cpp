struct WrongBound { static int values[3]; };
int WrongBound::values[2];  //! error

struct WrongElement { static int values[]; };
long WrongElement::values[2];  //! error

struct NonStatic {
  int values[];  //! error
  int after;
};
