// #340 item 1: a member class template is a member of its class. Access to it is checked
// ([class.access]), it cannot have its class's name ([class.mem.general]), and no other member
// of the class can have its name ([basic.scope.scope]/4).
class Private {
  template <class U> struct M { U u; };
};
Private::M<int> hidden; //! error

struct Same {
  template <class U> struct Same { U u; }; //! error
};

struct DataAfter {
  template <class U> struct M { U u; };
  int M; //! error
};

struct DataBefore {
  int M;
  template <class U> struct M { U u; }; //! error
};

struct ClassBefore {
  struct M {};
  template <class U> struct M { U u; }; //! error
};

struct FunctionAfter {
  template <class U> struct M { U u; };
  void M(); //! error
};

// The same rules for a member class template of a class template.
template <class T>
class PrivateOf {
  template <class U> struct M { U u; };
};
PrivateOf<int>::M<int> hidden_of; //! error

template <class T>
struct SameOf {
  template <class U> struct SameOf { U u; }; //! error
};

template <class T>
struct DataAfterOf {
  template <class U> struct M { U u; };
  int M; //! error
};
