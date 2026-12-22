// [class.mem]. A named field cannot reuse a name in the enclosing class.
typedef struct {
    int value;
    union { int code; } value; //! error:25
} Message;
