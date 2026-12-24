// [dcl.link]/5. The two static members may share a spelling without sharing an entity.
extern "C" {
    typedef int (*Read)(int);
    struct Source { static int (*slot)(int); };
    struct Backup { static int (*slot)(int); };
}
Read Source::slot = nullptr;
Read Backup::slot = nullptr;
static_assert(__is_same(decltype(Source::slot), Read));
static_assert(__is_same(decltype(Backup::slot), Read));
