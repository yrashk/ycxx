// [class.pre]: an unnamed struct with no declarators is ill-formed in ISO C++.
struct Outer {
  struct {  //! error
    int x;
  };
};
