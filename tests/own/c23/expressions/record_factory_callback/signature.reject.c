// N3096 6.2.7 and 6.7.6.3. The redeclaration changes the callback result tag.
#include "api.h"
struct Other { int x; int y; };
int inspect_pair(struct Other (*make)(int), int n);
//! error@4:5
