// [basic.lookup.elab] and [dcl.type.elab]. Skipping the object finds an unrelated typedef.
struct X;
typedef X T;
namespace C {
int T;
int f(struct T *); //! error
}
