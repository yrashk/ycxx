#include "api.h"

int check_local(int input) {
    Badge badge;
    (&badge)->serial = input;
    (&badge)->flags = 0;
    inspect(&badge, 1);
    {
        struct Badge badge;
        (&badge)->serial = 0;
        (&badge)->flags = 59;
        inspect(&badge, 2);
    }
    inspect(&badge, 3);
    return badge.serial;
}
