// N3096 6.2.5, 6.5.3.4 and 6.7.6.1.
// FLAGS: -pedantic-errors

int void_pointer_size(void)
{
    return sizeof(void);  //! error
}
