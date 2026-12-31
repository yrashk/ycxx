int main(void)
{
    if (shared.first != 13 || shared.second != 37)
        return 1;
    if (reverse.first != 41 || reverse.second != 59)
        return 2;
    if (pending.first != 0 || pending.second != 0)
        return 3;
    if (deferred.first != 61 || deferred.second != 83)
        return 4;
    if (plain.first != 89 || plain.second != 97)
        return 5;
    pending = reverse;
    pending.second = 103;
    return pending.first != 41 || reverse.second != 59;
}
