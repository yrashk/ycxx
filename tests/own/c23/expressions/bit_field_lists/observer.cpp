extern "C" {
#include "api.h"
}

int main() {
    int first = 41;
    int other = 73;
    Frame value{6, 117, 29, 70001, -211, &first, -27, {13, 257}, -15, -84003};
    if (frame_size() != sizeof(Frame)) return 1;
    if (read_header(&value) != 70153) return 2;
    if (read_body(&value) != -83999) return 3;
    if (!matches(&value, &first) || matches(&value, &other)) return 4;
    value.group = 2;
    value.last = 14;
    return read_header(&value) != 70126 || read_body(&value) != -83970;
}
