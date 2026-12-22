extern "C" {
typedef unsigned long Length;

static unsigned char *expected_out;
static Length *expected_len;
static const unsigned char *expected_in;
static Length expected_count;

void expect_forwarding(unsigned char *out, Length *len, const unsigned char *in,
                       Length count)
{
    expected_out = out;
    expected_len = len;
    expected_in = in;
    expected_count = count;
}

int forward_bytes(unsigned char *out, Length *len, const unsigned char *in,
                  Length count)
{
    if (out != expected_out || len != expected_len || in != expected_in)
        return 11;
    if (count != expected_count || *len != 41UL || *in != 17)
        return 12;

    *out = *in + 5;
    *len = count + 2UL;
    return -23;
}
}
