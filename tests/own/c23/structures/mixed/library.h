#ifndef STRUCTURES_LIBRARY_H
#define STRUCTURES_LIBRARY_H
#include "../config.h"

// WG14 N3096 6.7.2.1, 6.7.6.3. Vary aggregate layout and callback type separately.
#define LANES 2
typedef int Score;
struct Block {
    int lane[LANES];
};

#ifdef __cplusplus
extern "C" {
#elif __STDC_VERSION__ < 202311L
#error The providers require C23
#endif
typedef Score (*Visitor)(struct Block block, int index, Score total);
Score fold(struct Block block, int count, Score seed, Visitor visit);
struct Block summary(struct Block block, int delta);
#ifdef __cplusplus
}
#endif
#endif
