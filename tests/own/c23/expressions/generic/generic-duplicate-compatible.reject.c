int inspect_types(void)
{
    return _Generic(1u, unsigned int: 5, int: 8, signed int: 13); //! error@+0:50
}
