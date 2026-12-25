// N3220 6.2.1. An enumerator declared after the body cannot initialize this local.
int read_count(void)
{
    unsigned int bits = Later; //! error:25
    return bits != 0;
}
enum { Later = 7 };
