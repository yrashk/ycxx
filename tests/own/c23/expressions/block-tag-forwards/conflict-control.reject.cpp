// [dcl.type.elab]. A union declaration cannot redeclare a non-union class.
int conflict()
{
    struct Local;
    union Local; //! error
    return 0;
}
