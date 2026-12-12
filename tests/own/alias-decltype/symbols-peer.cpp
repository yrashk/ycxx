// The oracle's side of symbols.run.cpp: the declarations alone, so these calls name the
// test's specializations.
#define DEFINE(...) ;
#include "symbols.h"

long peer() {
  V v{};
  int k = 0;
  return conv(1) + *first(v) + by_second(&k) + second(1) + diff(v) + *ns::cpo_first(v) + *ns::cpo_trailing(v) + add(1, 2L) +
         (addr(&k) == nullptr);
}
