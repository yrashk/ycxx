typedef struct {
    unsigned char opcode;
    union {
        unsigned int decoded;
        int raw;
    } current;
    unsigned short checksum;
} NestedUnionFields;
