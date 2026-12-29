#include "records.h"

bool peer_arg(Four x) { return x.a == 0x813579bdu; }

bool peer_arg(Eight x) {
    return x.a == 0x12345678u && x.b == 0x90abcdefu;
}

bool peer_arg(Twelve x) {
    return x.a == 0x21436587u && x.b == 0x09badcfeu && x.c == 0xf1e2d3c4u;
}

bool peer_arg(Sixteen x) {
    return x.a == 0x31415926u && x.b == 0x53589793u &&
           x.c == 0x23846264u && x.d == 0x95358979u;
}

// Supply the source by address so a by-value argument cannot mask a result error.
bool peer_result_four() {
    Four source{0xd7c6b5a4u};
    Four x = read_four(&source);
    return x.a == source.a;
}

bool peer_result_eight() {
    Eight source{0x76543210u, 0xfedcba98u};
    Eight x = read_eight(&source);
    return x.a == source.a && x.b == source.b;
}

bool peer_result_twelve() {
    Twelve source{0xa1b2c3d4u, 0xe5f60718u, 0x92a3b4c5u};
    Twelve x = read_twelve(&source);
    return x.a == source.a && x.b == source.b && x.c == source.c;
}

bool peer_result_sixteen() {
    Sixteen source{0x27182818u, 0x28459045u, 0x23536028u, 0x74713526u};
    Sixteen x = read_sixteen(&source);
    return x.a == source.a && x.b == source.b && x.c == source.c && x.d == source.d;
}
