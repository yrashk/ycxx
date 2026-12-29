// [dcl.typedef] and [dcl.fct]. The two class parameters are distinct.
struct Debit { int amount; };
struct Credit { int amount; };
typedef int (*Post)(Debit);
typedef int (*Post)(Credit); //! error:15
