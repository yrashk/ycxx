struct Payload;

struct Snapshot {
    int serial;
    int mode;
};
typedef struct Snapshot Snapshot;

struct Request {
    int sequence;
    struct Payload *payload;
};

typedef int (*Notify)(int);
typedef enum { Deferred = -7, Recorded = 13 } Receipt;

int identify(Snapshot *);
int classify(int);
Receipt submit(Snapshot *, int, Notify, void *);
