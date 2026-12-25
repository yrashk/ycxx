// N3096 5.1.2.2.3. Reaching the closing brace returns zero.
int main(int count, char **arguments) {
    if (*(arguments + count) != nullptr) return 1;
    if (count > 0 && *arguments == nullptr) return 2;
}
