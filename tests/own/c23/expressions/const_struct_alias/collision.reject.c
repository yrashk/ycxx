// N3096 6.7 and 6.7.8. The same typedef cannot name a different type.
#include "api.h"
typedef struct Gauge Reading; //! error:22
