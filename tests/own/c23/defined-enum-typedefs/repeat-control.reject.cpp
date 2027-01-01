// [dcl.enum] and [dcl.typedef].
typedef enum Level { Low = -1, High = 2 } Old;
typedef enum Level { High = 2, Low = -1 } New; //! error
