// N3220 6.7.3.4p9 and 6.7.7.4p14. Matching member lists cannot unify distinct tags.
typedef struct Left { int id; } Input;
typedef struct Right { int id; } Output;
int select_item(Input *item);
int select_item(Output *item); //! error:5
