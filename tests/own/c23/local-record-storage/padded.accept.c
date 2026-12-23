// N3096 6.7.2.1 and 6.7.2.3. Each complete object includes the array and its padding.
struct Packet;
struct Packet {
    unsigned char prefix[3];
    unsigned long sequence;
    unsigned char suffix[9];
};
int reserve(void) {
    struct Packet incoming;
    struct Packet outgoing;
    return 0;
}
