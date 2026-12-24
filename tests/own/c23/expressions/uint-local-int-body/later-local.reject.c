// N3220 6.2.1. The second declarator is not visible to the first initializer.
int read_count(void)
{
    unsigned int before = after, after = 7; //! error:27
    return before != after;
}
