typedef int (*SnapshotCallback)(int);
typedef struct SnapshotRecord {
    int marker;
    SnapshotCallback callback;
    int seal;
} Packet;
typedef Packet Snapshot;
typedef struct Pending Ticket;

int observe_snapshot(const struct SnapshotRecord *, int);
int relay_snapshot(const struct SnapshotRecord *, int);
int observe_pending(int, struct Pending *);
int relay_pending(int, struct Pending *);
