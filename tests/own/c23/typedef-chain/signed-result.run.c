// N3220 6.7.1p4 and 6.7.9p3. Repeating an alias does not create another type.
typedef signed int Count;
typedef Count Distance;
typedef Distance Delta;
typedef int Delta;

int difference(Distance first, int last);
Delta difference(Count first, Delta last) {
    return last - first;
}

int main(void) {
    if (difference(13, 4) != -9)
        return 1;
    return 0;
}
