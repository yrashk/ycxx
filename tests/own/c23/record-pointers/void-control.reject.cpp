// [class.mem] and [basic.fundamental]. A non-static data member cannot have type void.
typedef struct {
    void context; //! error:10
} Handle;
