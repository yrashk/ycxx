// N3220 6.7.7.2 and 6.7.7.4. The qualifiers belong to the record.
#include "snapshot.h"
FrameView inspect(int index);
const volatile Frame *inspect(int);
Snapshot volatile const *inspect(int slot);
