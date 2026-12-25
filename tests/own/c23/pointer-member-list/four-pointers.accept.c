typedef unsigned char StreamByte;

struct StreamBuffer {
    unsigned sync;
    StreamByte *start, *current, *limit, *scratch;
    unsigned retries;
};
