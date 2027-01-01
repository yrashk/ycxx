// N3096 6.2.1 and 6.8.6.4. The outer parameter hides the function.
// FLAGS: -pedantic-errors
int twice(int);
int (*pick(int twice))(int)
{
    return twice;
}
//! error@6:12
