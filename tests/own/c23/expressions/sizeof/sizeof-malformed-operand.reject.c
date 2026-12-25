int measure_bad(void)
{
    return sizeof(1 + ); //! error@+0:23
}
