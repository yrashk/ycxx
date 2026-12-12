// The other side of closure-member-template-args.run.cpp, compiled by Clang: ycxx's
// specializations called by the names Clang gives them.
// The object-file name of an Itanium symbol: Mach-O prefixes C names with `_`, ELF does not.
#define LABEL_STR(p) #p
#define LABEL_PREFIX(p) LABEL_STR(p)
#define LABEL(name) __asm__(LABEL_PREFIX(__USER_LABEL_PREFIX__) name)
struct Empty {};
struct VI { int base; };
int visit(VI*, Empty*) LABEL("_ZN1VIiE5visitIZ3runvEUlOT_E_EEDaS3_");
int visit_ref(VI*, const Empty*) LABEL("_ZN1VIiE9visit_refIZ3runvEUlRKT_E_EEDaS4_");
int visit_two(VI*, int, Empty) LABEL("_ZN1VIiE9visit_twoIiZ3runvEUlT_PT0_E_EEDaS2_S3_");
int visit_all(VI*, Empty, Empty) LABEL("_ZN1VIiE9visit_allIJZ3runvEUlDpT_E_Z3runvEUliE_EEEDaS3_");
int peer_check() {
  VI v{10};
  Empty e;
  if (visit(&v, &e) != 11 || visit_ref(&v, &e) != 12) return 2;
  if (visit_two(&v, 3, e) != 6 || visit_all(&v, e, e) != 50) return 3;
  return 0;
}
