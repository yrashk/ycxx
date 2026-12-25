// N3096 6.5.2.2. Passing the adjusted vector still requires two pointer levels.
void inspect(char *text);

int main(int argc, char *argv[]) {
    inspect(argv); //! error
    return 0;
}
