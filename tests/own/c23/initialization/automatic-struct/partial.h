typedef int (*Action)(int);
struct Slot {
    int code;
    unsigned int count;
    Action action;
};
int verify(struct Slot *slot);
int reset(void);
struct Pair { int first; unsigned int second; };
int inspect_pair(struct Pair *pair);
int pair_case(void);
