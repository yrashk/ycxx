#ifndef PROCEDURAL_RANGE_H
#define PROCEDURAL_RANGE_H

// C++26 [dcl.link], WG14 N3096 6.2.2. Each input contains count > 0 elements.
#ifdef __cplusplus
extern "C" {
#endif

int range_minimum(const int *values, unsigned count);
int range_maximum(const int *values, unsigned count);

#ifdef __cplusplus
}
#endif

#endif
