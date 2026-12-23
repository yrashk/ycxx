#ifdef __cplusplus
extern "C" {
#endif
typedef int (*Hook)(int);
struct Slots { Hook first, spare; };

int alpha(int);
int bravo(int);
long wrong(int);
int install(struct Slots *);
int invoke_spare(const struct Slots *, int);
#ifdef __cplusplus
}
#endif
