// N3220 §§6.2.1, 6.5.5. A hidden typedef cannot supply a cast type.
typedef unsigned int Count;
int invalid(int Count) {
    return (Count) 7; //! error@4:19
}
