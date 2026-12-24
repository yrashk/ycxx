// N3220 6.2.7 and 6.7.3.4p9. Equal layouts cannot merge two unnamed structure types.
#include "snapshot.h"
typedef struct { int epoch; unsigned int size; } Copy;
Frame *acquire(void);
Copy *acquire(void); //! error:7
