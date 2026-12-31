// WG14 N3096 §§6.2.4, 6.5.2.5 and 6.7.10.
// EXIT: 42
// PEER: address-peer.cpp

int change_literal(int *address);

int literal_address(int input)
{
    return change_literal(&(int){input});
}

int main(void)
{
    return literal_address(11);
}
