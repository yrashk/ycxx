// [class.mem], [dcl.align]. Measure storage on the prefix and offsets on a
// separate, complete type with an element at the start of the tail.
struct NotePrefix { int id; char kind; };
struct NoteWithByte { int id; char kind; unsigned char payload[1]; };
struct Row { int key; int value; };
struct alignas(Row) PagePrefix { char kind; };
struct PageWithRow { char kind; Row rows[1]; };
