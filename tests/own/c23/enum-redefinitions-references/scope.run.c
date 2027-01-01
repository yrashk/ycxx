// N3096 6.2.1 and 6.7.2.2. Offset is still visible before its repeated declaration.
// EXIT: 0
enum Count { Offset = 3, Limit = Offset + 1, End };
enum Count { Limit = Offset + 1, End, Offset = Offset };

int main(void)
{
    if (Offset != 3 || Limit != 4) return 1;
    return End != 5;
}
