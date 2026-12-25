// N3096 6.7.3 and 6.7.6.3. The adjusted pointers are const, only the source elements are const.
typedef int Item;
void copy(const int *, int *);

void copy(const Item src[const], Item dst[const const 2]) {
    dst[0] = src[1];
    dst[1] = src[0];
}

int main(void) {
    const int source[] = {17, 29};
    int result[2] = {};
    copy(source, result);
    return result[0] != 29 || result[1] != 17;
}
