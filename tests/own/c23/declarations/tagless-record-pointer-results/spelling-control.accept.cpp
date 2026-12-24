// [dcl.link], [dcl.ptr] and [dcl.typedef]. Repeating the result through its synonym preserves C linkage.
#include "snapshot.h"
extern "C" {
FrameView inspect(int);
const volatile Frame *inspect(int);
Snapshot *acquire(void);
SnapshotPtr acquire(void);
}
