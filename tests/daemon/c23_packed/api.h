struct First { int a[1]; };
struct Last { int a[3]; };

#ifdef __cplusplus
extern "C" {
#endif
int after8(int, int, int, int, int, int, int, int,
           struct First, int, struct Last, int);
int after9(int, int, int, int, int, int, int, int, int,
           struct First, int, struct Last, int);
#ifdef __cplusplus
}
#endif
