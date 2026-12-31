extern "C" {
#include "api.h"
}

int main() {
    if (decide(0) != Denied || decide(1) != Granted) return 1;
    Reply reply{17, Pending, 19};
    if (approve(&reply) != Granted || reply.status != Granted) return 2;
    if (reject(&reply) != Denied || reply.status != Denied) return 3;
    return reply.serial != 17 || reply.guard != 19;
}
