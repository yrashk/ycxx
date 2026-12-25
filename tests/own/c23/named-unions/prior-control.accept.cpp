// [dcl.typedef] and [class.union]. An earlier typedef can name the incomplete union.
typedef union Storage Container;
typedef union Storage { unsigned char bytes[9]; long word; } Container;
