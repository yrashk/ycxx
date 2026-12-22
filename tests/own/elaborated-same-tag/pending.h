typedef struct Pending Pending;
struct Pending { int value; };
#ifdef __cplusplus
extern "C" {
#endif
int pending_snapshot(struct Pending *);
#ifdef __cplusplus
}
#endif
