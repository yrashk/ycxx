// [dcl.link], [dcl.typedef] and [dcl.ptr].
extern "C" {
typedef long GroveFeed(void *, char *, unsigned long);
typedef long GroveTake(void *, const char *, unsigned long);
typedef int GroveMove(void *, long *, int);
typedef int GroveClose(void *);
typedef struct GroveOperations {
    GroveFeed *feed;
    GroveTake *take;
    GroveMove *move;
    GroveClose *close;
} GroveOperations;
}
