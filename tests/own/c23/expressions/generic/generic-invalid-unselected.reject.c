int inspect_branch(void)
{
    return _Generic(1, int: 5, unsigned int: unknown_branch_value); //! error@+0:46
}
