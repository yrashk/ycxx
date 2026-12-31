// [dcl.typedef]. Different class types cannot redeclare one typedef name.
typedef struct North { int count; } Upper;
typedef struct South { int count; } Lower;
typedef Upper Selected;
typedef struct North Selected;
typedef Lower Selected; //! error:15
