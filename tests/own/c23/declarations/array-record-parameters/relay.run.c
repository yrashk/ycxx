// N3096 6.2.4, 6.3.2.1, 6.5.2.2, 6.7.2.1, 6.7.6.3 and 6.9.1.
// Each call copies the whole array, including when the parameter is forwarded.
// PEER: caller.cpp
// EXIT: 0
#include "api.h"
#include "relay.h"
