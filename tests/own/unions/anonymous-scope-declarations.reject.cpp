// [class.union.anon]/1: the names are bound in the union declaration's scope.
void block_scope() {
  int count = 0;
  union { long count; };  //! error
}

// [class.union.anon]/2: a namespace with external linkage requires static.
namespace external {
  union { int value; };  //! error
}
