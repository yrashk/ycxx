#define PREFIX __extension__
typedef union {
    __extension__ unsigned long long whole;
    unsigned int halves[2];
} Counter;

struct Envelope {
    unsigned char lead;
    __extension__ __extension__ unsigned long long total;
    PREFIX PREFIX unsigned int code;
    unsigned char end;
};
