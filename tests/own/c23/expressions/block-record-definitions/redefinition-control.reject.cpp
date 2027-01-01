// [basic.def.odr]. The block already contains a definition of this class.
int conflict()
{
    struct Local { int key; };
    struct Local { unsigned int key; }; //! error
    return 0;
}
