// N3220 6.2.3p1 and 6.7.1p4. The conflict is inside the child member list.
typedef struct {
    union {
        int code;
        char code; //! error:14
    } item;
} Message;
