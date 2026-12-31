// N3096 6.2.7 and 6.7.2.3. These definitions disagree on the member type.
int conflict(void)
{
    struct Local { int key; };
    struct Local { unsigned int key; };
    return 0;
}
//! error@5:12
