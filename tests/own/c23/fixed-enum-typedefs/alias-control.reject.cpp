// [dcl.enum] and [dcl.typedef].
typedef int Reply;
typedef enum Code : short { Done } Reply; //! error
