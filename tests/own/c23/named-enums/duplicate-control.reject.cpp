// [dcl.enum]. Both unscoped definitions introduce Shared in the enclosing scope.
enum First { Shared = 1 };
enum Second { Shared = 2 }; //! error
