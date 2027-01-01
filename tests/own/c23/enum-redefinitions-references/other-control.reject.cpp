// [dcl.enum]. Both unscoped enumerators introduce C into the enclosing scope.
enum R { C = 7 };
enum Other { C = 7 }; //! error
