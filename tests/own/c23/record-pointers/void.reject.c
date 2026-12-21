// N3220 6.2.5p24 and 6.7.3.2p3. A member cannot have incomplete type void.
typedef struct {
    void context; //! error:10
} Handle;
