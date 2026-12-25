// [over.load] and [dcl.typedef]. Return types alone cannot distinguish overloads.
typedef struct Left { int value; } Input;
typedef struct Right { int value; } Output;
Input *select_item(void);
Output *select_item(void); //! error:9
