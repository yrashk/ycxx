typedef int Poll(int);
typedef long Count(const char *, unsigned long);
typedef void Reset(void *);
typedef unsigned Stamp(void);

struct Actions {
    Poll *const poll;
    Count *volatile count;
    Reset *const volatile reset;
    Stamp *stamp;
};
