// N3220 6.7.3.4p13 and 6.7.9p3. Both names already denote the same complete structure.
struct Frame { int sequence; };
typedef struct Frame Packet;
typedef Packet *Handle;
typedef struct Frame *Handle;
