// N3096 6.2.1. The callback parameter has no binding in the factory body.
int (*pick(int index))(int value)
{
    return value;
}
//! error@4:12
