// [basic.scope.pdecl] and [expr.log.or]. A skipped operand still requires lookup.
enum { Ready = 1 };
static_assert(Ready || Later); //! error:24
enum { Later = 1 };
