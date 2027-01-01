// N3096 6.8.6.4. An incompatible function designator cannot initialize the result.
// FLAGS: -pedantic-errors
int combine(int, int);
int (*pick(void))(int)
{
    return combine;
}
//! error@6:12
