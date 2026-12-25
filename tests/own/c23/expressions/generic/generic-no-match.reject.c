int inspect_match(void)
{
    return _Generic(1ULL, unsigned int: 5, int: 8); //! error@+0:21
}
