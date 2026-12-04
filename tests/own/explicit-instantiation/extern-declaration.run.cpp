// [temp.explicit]. The declaration suppresses local instantiation, where
// Payload is incomplete. The peer defines Payload and supplies the specialization.
// PEER: extern-provider.cpp
// XFAIL: ycxx diagnoses the declaration and tries to instantiate the incomplete type locally (#315).
#include "extern-template.hpp"

extern template int read<Payload>(const Payload*);
int main() { return read(static_cast<const Payload*>(nullptr)) != 42; }
