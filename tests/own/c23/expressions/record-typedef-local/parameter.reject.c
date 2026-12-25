// N3220 6.2.1 and 6.7.1. The local would redeclare a parameter in the same scope.
typedef struct Request Request;
int preserve(int count, int item)
{
    Request *item; //! error:14
    return count;
}
