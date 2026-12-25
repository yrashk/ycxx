int inspect_default(void)
{
    return _Generic(1, int: 5, default: 8, default: 13); //! error@+0:44
}
