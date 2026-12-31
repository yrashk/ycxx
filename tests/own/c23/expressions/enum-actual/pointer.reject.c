// N3096 6.5.2.2p2. A cast of a variable to Action cannot supply an object pointer.
#include "api.h"
void receive(int *);
void bad(int code) {
    receive((Action)code); //! error:13
}
