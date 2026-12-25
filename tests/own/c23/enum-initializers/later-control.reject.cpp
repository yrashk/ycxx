// [basic.scope.pdecl] and [expr.log.or]. The second enumerator is not yet visible.
enum { First = 1 || Later, Later = 2 }; //! error:21
