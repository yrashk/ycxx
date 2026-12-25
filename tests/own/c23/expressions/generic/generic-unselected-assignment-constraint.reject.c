int inspect_assignment(void)
{
    return _Generic(1, int: 5, unsigned int: (1 = 2)); //! error@+0:49
}
