// N3096 6.2.1 and 6.6. The later enumerator is not yet in scope.
enum Order { First = Later, Later = 4 }; //! error:22
