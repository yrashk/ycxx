extern "C" {
#include "api.h"
}

// These forms occupy one and two integer argument units on the native targets.
static_assert(sizeof(Token) == 4);
static_assert(sizeof(Packet) == 12);

extern "C" int observe(Token token, Packet packet) {
    if (token.tag != 99 || token.shift != -3027 || token.index != 3571) return 1;
    if (packet.stamp != 137 || packet.series != 105009) return 2;
    if (packet.offset != -740001 || packet.check != 399) return 3;
    token.shift = 7;
    packet.check = 17;
    return token.shift != 7 || packet.check != 17;
}

int main() {
    Token token{99, -3027, 3571};
    Packet packet{137, 105009, -740001, 399};
    if (read_token(token) != 643) return 1;
    if (read_packet(packet) != -634456) return 2;
    Token small = echo_token(token);
    if (small.tag != 99 || small.shift != -3027 || small.index != 3571) return 3;
    Packet large = echo_packet(packet);
    if (large.stamp != 137 || large.series != 105009) return 4;
    if (large.offset != -740001 || large.check != 399) return 5;
    if (forward_values(token, packet)) return 6;
    return token.shift != -3027 || packet.check != 399;
}
