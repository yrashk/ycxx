typedef struct { int epoch; unsigned int size; } Snapshot;
typedef Snapshot Frame;
typedef Snapshot *SnapshotPtr;
typedef const volatile Snapshot *FrameView;
