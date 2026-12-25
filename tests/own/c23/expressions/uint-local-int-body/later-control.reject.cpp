// [basic.scope.pdecl]. The second name has not reached its point of declaration.
int read_count()
{
    unsigned int before = after, after = 7; //! error
    return before != after;
}
