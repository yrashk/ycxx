// N3220 6.7.3.4p13 and 6.7.7.2p1. The pointer result refers to a visible incomplete type.
struct Channel;
struct Channel *open_channel(int index);
struct Channel *open_channel(int);
