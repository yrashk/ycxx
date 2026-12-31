#include "control.h"
extern "C" {
#include "api.h"
}

int main() {
    Sample item = {5, {13, 23}, {31}, {47}, 59};
    if (sample_size() != sizeof(Sample))
        return 1;
    if (end_offset() != __builtin_offsetof(Sample, span) + __builtin_offsetof(Span, end))
        return 2;
    if (level_offset() != __builtin_offsetof(Sample, reading))
        return 3;
    if (code_offset() != __builtin_offsetof(Sample, code) || alias_offset() != code_offset())
        return 4;
    if (read_end(&item) != 23 || read_level(&item) != 47 || read_code(&item) != 31)
        return 5;
    set_end(&item, -17);
    if (item.span.end != -17 || item.code != 31 || item.reading.level != 47)
        return 6;
    set_level(&item, 73);
    if (item.reading.level != 73 || item.span.end != -17 || item.code != 31)
        return 7;
    set_code(&item, -89);
    if (item.code != -89 || item.span.end != -17 || item.reading.level != 73)
        return 8;
    return item.head != 5 || item.span.start != 13 || item.guard != 59;
}
