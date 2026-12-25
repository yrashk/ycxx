struct Slot { char mark; long value; };
typedef struct Slot Slot;
typedef union { struct Slot slot; unsigned char bytes[24]; unsigned long align; } ByTag;
typedef union { Slot slot; unsigned char bytes[24]; unsigned long align; } ByAlias;
