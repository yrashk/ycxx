extern "C" {
#include "api.h"
}

static const unsigned char input = 73;
static unsigned char output;
static int calls;
static bool failed;

extern "C" void transfer(const void *src, void *dst) {
    if (++calls != 1 || src != &input || dst != &output) {
        failed = true;
        return;
    }
    *static_cast<unsigned char *>(dst) = *static_cast<const unsigned char *>(src);
}

extern "C" int compare_bytes(const unsigned char *src, const unsigned char *dst) {
    ++calls;
    if (src != &input || dst != &output) return -1;
    return *src == *dst ? 41 : 43;
}

extern "C" Result confirm(const void *src, void *dst) {
    ++calls;
    if (!src && !dst) return Skipped;
    if (src != &input || dst != &output) {
        failed = true;
        return Skipped;
    }
    *static_cast<unsigned char *>(dst) = 83;
    return Moved;
}

int main() {
    Transfer job{13, &input, &output};
    forward(&job);
    if (calls != 1 || failed || output != 73) return 1;
    if (compare(&job) != 41 || calls != 2) return 2;
    if (finish(&job) != 31 || calls != 3 || failed || output != 83) return 3;
    if (compare(&job) != 43 || calls != 4) return 4;
    const Transfer empty{17, nullptr, nullptr};
    if (finish(&empty) != -19 || calls != 5 || failed) return 5;
    return job.tag != 13 || job.source != &input || job.target != &output;
}
