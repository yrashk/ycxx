// #2533: <valarray> compiles: copying `valarray<size_t>` inside `__valarray_indexed<size_t>`'s defaulted
// copy constructor no longer instantiates `mask_array<size_t>` and `indirect_array<size_t>`, whose
// base is that class, before it is complete ([temp.inst]/9).
#include <valarray>

std::valarray<double> scale(const std::valarray<double>& v, double k) { return v * k; }
