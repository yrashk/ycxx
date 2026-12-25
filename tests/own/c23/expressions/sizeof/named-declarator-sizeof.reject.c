// N3096 6.2.5, 6.5.3.4 and 6.7.6.1.
// FLAGS: -pedantic-errors

int int_pointer_size(void)
{
    return sizeof(int *named_pointer);  //! error
}
