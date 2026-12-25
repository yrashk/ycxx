// N3220 §§6.7.3.1, 6.7.8. A typedef name cannot be combined with unsigned.
typedef int Number;
int invalid(int n) {
    return (unsigned Number)n; //! error
}
