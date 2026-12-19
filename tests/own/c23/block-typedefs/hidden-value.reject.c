// N3096 6.2.1 and 6.5.1. The inner typedef hides the parameter.
int inspect(int value) {
    {
        typedef int value;
        return value; //! error:16
    }
}
