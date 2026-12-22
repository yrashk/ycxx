// [expr.call] and [stmt.return]. The second argument and result retain their high bits.
typedef unsigned long Count;
typedef struct Stream *StreamRef;
Count limit(StreamRef stream, Count length) { return stream ? 0 : length; }
static inline Count relay(StreamRef stream, Count length) { return limit(stream, length); }
int main() { return relay(nullptr, 0x100000007UL) != 0x100000007UL; }
