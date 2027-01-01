// [class.union.anon]. The union member w has its own member scope.
struct Wide { long k; long l; };
struct View { union { int i; Wide w; }; };
View v1;
int main()
{
    v1.k = 3; //! error
    return 0;
}
