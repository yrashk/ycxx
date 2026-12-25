// N3096 6.5.3.4 and 6.7.10p15. Use the inferred size with and without the terminator.
const char label[] = "red";
const char exact[sizeof label - 1] = "red";
const char padded[sizeof label + 2] = "red";
