// A library whose import an archive member of the executable's link defines.
extern "C" int imported_value();
extern "C" int importer() { return imported_value() + 1; }
