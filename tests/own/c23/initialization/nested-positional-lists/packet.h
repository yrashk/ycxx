enum Kind { Idle, Ready = 7 };
struct Pair { int first; int second; };
union Payload { int number; struct Pair pair; };
struct Packet {
    enum Kind kind;
    union Payload data;
    struct Pair bounds;
    int tail;
};
int inspect(struct Packet *p, int mode);
int filled(void);
int partial(void);
