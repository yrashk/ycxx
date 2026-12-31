struct Packet { unsigned char kind; long sequence; int flags; };
typedef struct Packet Frame;
union Payload { int number; long ticks; };
typedef union Payload Data;

int sequence_offset(void);
int flags_offset(void);
int ticks_offset(void);
