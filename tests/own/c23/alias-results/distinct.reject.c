// N3220 6.7.3.4p9 and 6.7.7.4p14. Identical members do not make distinct tags compatible.
typedef struct Left { int value; } Input;
typedef struct Right { int value; } Output;
Input *select_item(void);
Output *select_item(void); //! error:9
