struct Grid { char lead; int count; };
struct Site {
    int number;
    struct Grid grid;
    struct { int status; int count; };
};
struct Header {
    char tag;
    struct Site site;
    struct { char lead; int count; } details;
    union { int code; long raw; } payload;
};
typedef struct Header Packet;
