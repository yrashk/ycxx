int incomplete_discarded_operand(void)
{
    return 0 ? (7 + ) : 19; //! error@+0:21
}
