// N3096 6.2.1 and 6.5.2.2p2. The inner pointer hides the enum parameter.
#include "api.h"
int bad(Command command, int *p) {
    {
        int *command = p;
        return accept_command(command); //! error:31
    }
}
