struct Base { template<class T> struct Result {}; };

struct Derived : Base {
  template<class T> struct Result<T*> {};  //! error
};
