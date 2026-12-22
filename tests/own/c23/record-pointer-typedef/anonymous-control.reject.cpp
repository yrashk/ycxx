// [dcl.typedef]. The two unnamed classes are distinct types.
typedef struct { int length; } Width;
typedef struct { int length; } Height;
typedef Width *Measure;
typedef Height *Measure; //! error:17
