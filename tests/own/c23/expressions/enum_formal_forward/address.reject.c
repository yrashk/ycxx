// N3096 6.5.2.2 and 6.5.16.1. The address cannot supply an enum value.
#include "api.h"
int bad(Command command) {
    return accept_command(&command); //! error:27
}
