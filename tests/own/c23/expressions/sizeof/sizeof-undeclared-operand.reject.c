int measure_missing(void)
{
    return sizeof(unknown_size_operand + 1); //! error@+0:19
}
