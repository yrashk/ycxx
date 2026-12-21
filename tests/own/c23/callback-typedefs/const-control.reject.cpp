// [dcl.ptr] and [dcl.typedef]. The second typedef drops the pointer qualifier.
typedef int (*const Read)(int);
typedef int (*Read)(int); //! error:15
