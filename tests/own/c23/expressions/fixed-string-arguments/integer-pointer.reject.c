int read_cells(int *);

int pass_wrong_pointer(void)
{
    return read_cells("Opal8");  //! error
}
