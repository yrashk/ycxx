module;
#include "temp.dep.candidate-1.X.h"
#include "temp.dep.candidate-1.G.h"
export module M1;
export template<typename T>
void g(T t) {
  g_impl(t, Q::X{ });   // ADL in definition context finds Q::g_impl, g_impl not discarded
}
