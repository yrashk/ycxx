#ifndef TEST_C23_TAGLESS_RETURN_TYPES_H
#define TEST_C23_TAGLESS_RETURN_TYPES_H

typedef struct { int payload; } Cargo;
typedef Cargo *CargoRef;
typedef const Cargo *ConstCargoRef;

#ifdef __cplusplus
extern "C" {
#endif
CargoRef select_next(CargoRef first, CargoRef next);
const Cargo *select_const(ConstCargoRef first, ConstCargoRef next);
#ifdef __cplusplus
}
#endif

#endif
