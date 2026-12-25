// [over.load] and [dcl.link]. Return types alone cannot distinguish these functions.
extern "C" {
typedef int (*Poll)(void);
typedef long (*Sample)(void);
Poll current(int);
Sample current(int); //! error
}
