static int count;
int lower(void)
{
    count = count + 3;
    return count;
}
int upper(void)
{
    count = count + 11;
    return count;
}
