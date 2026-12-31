#include "api.h"

enum Result decide(int allow) {
    if (allow) return Granted;
    return Denied;
}

enum Result approve(struct Reply *p) {
    return (p->status = Granted);
}

enum Result reject(struct Reply *p) {
    return (p->status = Denied);
}
