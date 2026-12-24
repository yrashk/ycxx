// [over.load]. Return types alone cannot distinguish the two declarations.
#include "snapshot.h"
typedef struct { int epoch; unsigned int size; } Copy;
extern "C" Frame *acquire(void);
extern "C" Copy *acquire(void); //! error
