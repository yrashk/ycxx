#include "api.h"

int capture(int code) {
    Phase result;
    result = sample_phase(code);
    return result;
}

int compare_samples(int first, int second) {
    Stage before;
    Phase after;
    before = sample_phase(first);
    after = sample_phase(second);
    return before - after;
}
