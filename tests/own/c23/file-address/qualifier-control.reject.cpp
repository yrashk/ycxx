// [conv.qual]. Initialization cannot discard const.
// FLAGS: -pedantic-errors
const int value = 11;
int *p = &value; //! error
