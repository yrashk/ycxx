#include "prefix.h"
extern "C" {
#include "api.h"
}

int main() {
    if (payload_offset() != __builtin_offsetof(NoteWithByte, payload))
        return 1;
    if (note_size() != sizeof(NotePrefix) || note_alignment() != alignof(NotePrefix))
        return 2;
    if (rows_offset() != __builtin_offsetof(PageWithRow, rows))
        return 3;
    if (page_size() != sizeof(PagePrefix) || page_alignment() != alignof(Row))
        return 4;
    return 0;
}
