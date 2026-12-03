// A library that needs glibc's versions and defines none: DT_VERSYM and DT_VERNEED, no DT_VERDEF.
extern "C" int puts(const char*);
extern "C" int needs() { return puts("needs") < 0 ? 1 : 42; }
