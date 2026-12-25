// N3220 6.7.7.2, 6.7.7.4 and 6.7.9. Both result spellings point to the same record.
#include "snapshot.h"
Snapshot *acquire(void);
SnapshotPtr acquire(void);
Frame *acquire(void);
