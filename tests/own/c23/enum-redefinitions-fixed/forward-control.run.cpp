// [dcl.enum]. Use matching opaque declarations around the single C++ definition.
// EXIT: 0
enum Code : int;
enum Code : signed int { Back = -1, Next = 1 };
enum Code : signed;

int main() { return Back != -1 || Next != 1; }
