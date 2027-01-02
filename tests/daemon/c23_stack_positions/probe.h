// Original #5033 black-box test types. Both records are trivial integer arrays.
struct First { int a[1]; };
struct Last { int a[3]; };
static_assert(sizeof(int) == 4 && sizeof(struct First) == 4 && sizeof(struct Last) == 12);
static_assert(alignof(struct First) == 4 && alignof(struct Last) == 4);
#ifdef __cplusplus
extern "C" {
#endif
int from8(int selector);
int from9(int selector);
int receive8(int, int, int, int, int, int, int, int, struct First, int, struct Last, int);
int receive9(int, int, int, int, int, int, int, int, int, struct First, int, struct Last, int);
int scan8(int, int, int, int, int, int, int, int, struct First, int, struct Last, int);
int scan9(int, int, int, int, int, int, int, int, int, struct First, int, struct Last, int);
int extended8(int, int, int, int, int, int, int, int, struct First, int, struct Last, int,
              int, int, int, int, int, int, int, int);
int extended9(int, int, int, int, int, int, int, int, int, struct First, int, struct Last, int,
              int, int, int, int, int, int, int, int);
int send8(int offset, int expected, int base, int extended);
int send9(int offset, int expected, int base, int extended);
#ifdef __cplusplus
}
#endif
