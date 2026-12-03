// [class.static.data]/5: an unnamed class and any class inside it cannot have static data members.
struct Outer {
  struct {
    static int s;  //! error
  } direct;
  struct {
    struct Inner {
      static int nested;  //! error
    };
  } indirect;
};
