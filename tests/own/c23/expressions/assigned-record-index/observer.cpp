extern "C" {
#include "api.h"
}

static Sample samples[] = {{0, 3}, {3, 2}, {0, 1}, {3, 2}};
static int calls;
static bool failed;

extern "C" Sample *select_samples(int start, Sample *base) {
    ++calls;
    if (base != samples || start != 1)
        failed = true;
    return samples + 1;
}

int main() {
    int counts[4] = {};
    count_pair(samples, counts, 0);
    if (failed || calls != 1 || counts[1] != 1 || counts[2] != 1) return 1;
    count_run(samples, counts);
    if (failed || calls != 2 || counts[1] != 2 || counts[2] != 3) return 2;
    if (samples[1].bucket != 1 || samples[0].bucket != 3 || samples[3].bucket != 2) return 5;
    repeat_run(samples, counts, 0);
    repeat_run(samples, counts, -1);
    if (calls != 2 || counts[1] != 2 || counts[2] != 3) return 3;
    repeat_run(samples, counts, 2);
    if (failed || calls != 3 || counts[1] != 6 || counts[2] != 5) return 4;
    return counts[0] != 0 || counts[3] != 0;
}
