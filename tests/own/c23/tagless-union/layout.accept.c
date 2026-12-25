typedef union {
    unsigned char octets[9];
    unsigned long long sequence;
} FramePayload;

typedef union {
    unsigned short marker;
    unsigned char octet;
} SignalPayload;
