#include "api.h"

struct Token echo_token(struct Token value) {
    return value;
}

struct Packet echo_packet(struct Packet value) {
    return value;
}

int read_token(struct Token value) {
    return value.shift + value.tag + value.index;
}

int read_packet(struct Packet value) {
    return value.stamp + value.series + value.offset + value.check;
}

int forward_values(struct Token token, struct Packet packet) {
    if (observe(token, packet)) return 1;
    return token.shift != -3027 || packet.check != 399;
}
