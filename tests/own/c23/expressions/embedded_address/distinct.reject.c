// N3096 6.2.7 and 6.5.2.2. Identical member lists do not unify tags.
#include "api.h"
struct Copy { int label; int setting; };
void edit(struct Copy *);
void bad(struct Console *p) {
    edit(&p->left); //! error:10
}
