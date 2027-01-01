enum { N = 2 };
typedef int A[N];
static_assert(sizeof(A) == 2 * sizeof(int));

int second(A values)
{
    return values[1];
}

int main(void)
{
    int values[2] = {11, 13};
    return second(values) != 13;
}
