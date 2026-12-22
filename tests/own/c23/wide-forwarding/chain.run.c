// N3096 6.5.2.2p2,6 and 6.8.6.4p3. Neither call nor return narrows the unsigned long.
// PEER: observer.cpp
typedef unsigned long Count;
typedef struct Stream *StreamRef;
extern Count limit(StreamRef stream, Count source_len);
static inline Count relay(StreamRef stream, Count source_len) {
    return limit(stream, source_len);
}
Count bound(StreamRef stream, Count source_len) {
    return relay(stream, source_len);
}
