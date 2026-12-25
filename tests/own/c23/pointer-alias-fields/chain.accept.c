// N3220 6.7.9p3 and 6.7.7.3p3. A second typedef preserves the pointer element type.
typedef unsigned char *Buffer;
typedef Buffer Slice;
typedef struct {
    Slice current;
    Slice pending[3];
} Queue;
