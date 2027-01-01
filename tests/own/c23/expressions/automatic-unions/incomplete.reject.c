// N3096 6.7 and 6.7.2.3. The later definition cannot complete the local object in time.
union Pending;
int bad(void)
{
    union Pending item;
    return 0;
}
union Pending { int value; };
//! error@5:19
