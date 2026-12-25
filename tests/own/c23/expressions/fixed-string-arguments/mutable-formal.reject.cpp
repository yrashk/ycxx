// FLAGS: -pedantic-errors

int verify_cpp(char *);

int pass_cpp_literal()
{
    return verify_cpp("Birch6");  //! error
}
