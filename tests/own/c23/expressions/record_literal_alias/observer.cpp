extern "C" {
#include "api.h"
}

static int calls;
static int expected;

extern "C" int inspect(Reading *sample, Limit *limit) {
    ++calls;
    if (!sample || sample->channel != 17 || sample->value != expected)
        return 1;
    if (!limit || limit->channel != expected || limit->value != -31)
        return 2;
    sample->value = 59;
    return limit->channel != expected;
}

int main() {
    if (tagged(-19) != -19 || tagless(37) != 37)
        return 3;
    expected = 11;
    if (submit_samples(expected) || calls != 1)
        return 4;
    expected = -43;
    return submit_samples(expected) || calls != 2;
}
