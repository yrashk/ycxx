// GNU declaration prefix on consecutive external declarations, N3096 6.9p1.
#define PREFIX __extension__
PREFIX PREFIX typedef struct {
    long long quotient;
    long long remainder;
} Division;
PREFIX PREFIX extern long long convert(const char *text);
