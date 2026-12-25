// N3096 6.7.6.3. Pointee qualification still affects function compatibility.
int inspect(int x, const int *p);
int inspect(int x, int *) { //! error:5
    return x;
}
