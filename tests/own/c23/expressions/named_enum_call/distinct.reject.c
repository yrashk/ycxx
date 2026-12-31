// N3096 6.2.7 and 6.7.6.3. The second declaration changes the enum tag.
#include "api.h"
enum Other { Low = -17, High = 31 };
enum Other classify(int); //! error:12
