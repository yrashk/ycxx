#include "stream-like-peer.h"
Base::~Base() { log(10); }
int Base::sync() { return -1; }
Is::Is() { log(20); }
Is::~Is() { log(21); }
Os::Os() { log(30 + put(0)); }
Os::~Os() { log(31); }
int Os::put(int c) { return c + 100; }
IOs::IOs() { log(40); }
IOs::~IOs() { log(41); }
int peer_write(Os& os, int c) { return os.put(c); }
int peer_sync(Base& base) { return base.sync(); }
void peer_destroy(Base* base) { delete base; }
Count* peer_make_count() { return new Count; }
