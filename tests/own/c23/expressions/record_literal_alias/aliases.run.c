// N3096 6.2.3, 6.5.2.5, 6.7.8 and 6.7.10. The aliases preserve two distinct types.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

int submit_samples(int n) {
    return inspect(&(Measurement){.value = n, .channel = 17}, &(Threshold){n, -31});
}

int tagged(int n) {
    return (Sample){23, n}.value;
}

int tagless(int n) {
    return (Limit){.channel = n}.channel;
}
