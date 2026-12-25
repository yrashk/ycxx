// EXIT: 53
int main(void)
{
    int sample = 13;
    return 41 + 4 * (sizeof sample == sizeof(int))
        + 8 * (sizeof sizeof +sample == sizeof sizeof(int));
}
