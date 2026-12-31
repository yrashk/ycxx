#include "api.h"

Receipt relay(struct Sender *sender, const void *data, unsigned long size, Action action) {
    return submit(sender, data, &size, 0, nullptr, action);
}
