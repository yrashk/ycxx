extern "C" int row(int);
extern "C" int slot(int);
extern "C" int tagless(int);
extern "C" int cell(int);

int main()
{
    if (row(13) != 23 || row(-19) != -9) return 1;
    if (slot(29) != 29) return 2;
    if (tagless(37) != 26) return 3;
    return cell(41) != 41;
}
