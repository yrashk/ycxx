#define MEMBER_LEAD __extension__

typedef struct {
    MEMBER_LEAD unsigned char octets[9];
    __extension__ MEMBER_LEAD unsigned long long sequence;
} TaggedSequence;

typedef union {
    __extension__ unsigned char octets[9];
    MEMBER_LEAD MEMBER_LEAD unsigned long long sequence;
} OverlaidSequence;
