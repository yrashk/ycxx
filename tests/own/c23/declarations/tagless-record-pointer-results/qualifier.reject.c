// N3220 6.7.1p5, 6.7.7.2 and 6.7.7.4p14. The later result loses pointee volatile.
#include "snapshot.h"
FrameView inspect(int);
const Frame *inspect(int); //! error:14
