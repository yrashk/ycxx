int check_width(const char *, int);

int omit_width(void)
{
    return check_width("Moss4");  //! error
}
