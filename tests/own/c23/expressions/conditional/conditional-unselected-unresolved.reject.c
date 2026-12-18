int invalid_discarded_operand(void)
{
    return 1 ? 19 : missing_choice; //! error@+0:21
}
