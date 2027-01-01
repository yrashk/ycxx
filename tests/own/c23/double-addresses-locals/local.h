int check(int dp)
{
    {
        double *dp = nullptr;
        const double *view = dp;
        double *other;
        other = dp;
        view = other;
        if (view) return 1;
    }
    return dp != 17;
}

int main(void)
{
    return check(17);
}
