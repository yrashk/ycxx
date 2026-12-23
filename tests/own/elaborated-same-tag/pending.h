typedef struct Pending Pending;
#ifdef __cplusplus
extern "C" {
#endif
int pending_snapshot(struct Pending *);
#ifdef __cplusplus
}
#endif
struct Pending { int value; };
