// N3096 6.3.2.1 and 6.6. Each pointer designates the first element of its array.
static int data[3] = {13, 17, 19};
int *cursor = data;
static const int *reader = {data,};
char text[] = "ab";
static char *letters = (text);

int main(void) {
    if (cursor != data || reader != data || letters != text) return 1;
    if (*cursor != 13 || *letters != 'a') return 2;
    *cursor = 31;
    *letters = 'z';
    if (*reader != 31 || data[0] != 31 || text[0] != 'z') return 3;
    return data[1] != 17 || text[1] != 'b';
}
