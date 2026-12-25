// N3220 6.2.3p1 and 6.7.1p4. Both members occupy the same name space.
typedef union Event {
    int code;
    char code; //! error:10
} Event;
