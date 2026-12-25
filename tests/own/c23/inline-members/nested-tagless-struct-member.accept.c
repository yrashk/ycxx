typedef union {
    unsigned int status;
    struct {
        char key;
        int quantity;
    } payload;
} NestedStructFields;
