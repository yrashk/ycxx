// N3096 6.2.3p1 and 6.6p8. The first member does not hide the ordinary enumerator.
enum { Width = 3 };
typedef struct {
    int Width;
    unsigned char bytes[Width];
} Row;
