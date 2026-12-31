// WG14 N3096 §§6.2.4, 6.5.2.5 and 6.7.10.
// EXIT: 41

int literal_value(int input)
{
    return (int){2 * input + 7};
}

int main(void)
{
    return literal_value(17);
}
