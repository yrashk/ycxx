// [class.union] and [class.union.anon]. Assigning to each trivial arm starts its lifetime.
// EXIT: 0
struct Small { int i; int j; };
struct Wide { long k; long l; };
struct View {
    union { Small s; Wide w; };
    int m;
};
View v1;

int main()
{
    v1.s.i = 2;
    if (v1.s.i != 2) return 1;
    v1.w.k = 5;
    return v1.w.k != 5;
}
