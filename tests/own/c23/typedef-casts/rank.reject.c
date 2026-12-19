// N3220 §§6.7.3.1, 6.7.8. A typedef name cannot be combined with long.
typedef int Number;
int invalid(int n) {
    return (Number long)n; //! error@4:20
}
