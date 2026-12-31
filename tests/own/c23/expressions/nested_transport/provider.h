#include "api.h"

struct Label copy_label(struct Label value) {
    return value;
}

union Choice copy_choice(union Choice value) {
    return value;
}

union Payload copy_payload(union Payload value) {
    return value;
}

struct Envelope copy_envelope(struct Envelope value) {
    return value;
}

int relay_small(struct Label label, union Choice choice) {
    return check_small(label, choice);
}

int relay_large(union Payload payload, struct Envelope envelope) {
    return check_large(payload, envelope);
}
