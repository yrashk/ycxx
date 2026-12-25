// EXIT: 39
int sample_bias = 18;

int combine_values(int sample)
{
    return 3 * _Generic(0u, unsigned int: sample, int: sample_bias)
        + _Generic(0, int: sample_bias, unsigned int: sample);
}

int main(void)
{
    return combine_values(7);
}
