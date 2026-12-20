"""Exchange native C objects with x86-64 Linux C compilers (#3419)."""

import os
from pathlib import Path
import shutil
import subprocess
import sys

from c23_native_activation import TARGET, driver_image, execute
from process import Env, failures


# Bootstrap peers using -std=c2x may predate the bool keyword.
BOOL_TYPE = """#if __STDC_VERSION__ >= 202311L
typedef bool NarrowBool;
#else
typedef _Bool NarrowBool;
#endif
"""


# N3096 §§6.2.2, 6.5.2.2 and 6.5.3.2. System V AMD64 psABI §3.2.3 passes the
# seventh INTEGER argument on the stack. The call back reads a live automatic
# object through a pointer. A permutation of the first six values reduces the sum.
#
# N3096 §§6.3.1.3, 6.5.2.2 and 6.8.6.4 (#4085). Each recursive step adds
# UINT_MAX via a peer callback. The inner call produces 2*UINT_MAX - 3,
# which must survive both return and argument passing before the final step.
#
# N3096 §§6.5.16.1, 6.8.2 and 6.8.5.1 (#3929). A count of 2^32
# visits the body three times (2^32, 2^16, 1). Incrementing the unsigned
# step before adding it yields UINT_MAX, 0 and 1, in that order.
#
# N3096 §§6.3.2.1, 6.3.2.3, 6.5.2.4, 6.5.6 and 6.5.16.2 (#4089).
# The full sum is 2^32 on AMD64. The empty range starts one past the
# array, and the single negative element checks sign extension to long.
#
# N3096 §§6.5.2.1, 6.5.13, 6.8.4.1 and 6.8.5.1 (#4091). Find the last
# equal key by searching for the first greater key. The reversed subscript
# probes the midpoint, and the final short circuit protects the lower bound.
#
# N3096 §§6.5.2.1, 6.5.2.4, 6.5.3.1, 6.5.16 and 6.8.5 (#4092).
# Both algorithms write only an interior range. Reverse the sort order
# and start the histogram from nonzero counts to test additive updates.
#
# N3096 §§6.3.1.1, 6.3.2.1, 6.5.2.1, 6.5.6 and 6.7.10 (#3978, #4094).
# Pack bytes in source order so a signed read, a word-scaled address or
# a misplaced zero in the omitted tail changes the result.
#
# N3096 §§6.3.2.1 and 6.4.5 (#3968). Retain both pointers beyond
# publish_text and intervening calls. Never write through the mutable
# pointer or compare addresses of potentially pooled literal objects.
#
# N3096 §§6.3.1.2–3, 6.5.2.1, 6.5.6 and 6.5.16.1 (#4168).
# Exchange interior elements at byte, halfword and doubleword strides.
# Both neighbors must survive each store. A high bit alone sets the flag.
#
# N3096 §§6.3.1.2–3, 6.5.2.2 and 6.8.6.4 (#4107). Each narrow type
# crosses the boundary in a register and on the stack (AMD64 psABI §3.2.3).
# Plain char is signed on this target. The true inputs have zero low bytes.
CALLER = BOOL_TYPE + """int relay(int, int, int, int, int, int, int);
int exchange_elements(signed char *, short *, unsigned short *, NarrowBool *, long long *);
int narrow_args(char, signed char, unsigned char, short, unsigned short, NarrowBool,
                char, signed char, unsigned char, short, unsigned short, _Bool);
char as_char(int);
signed char as_signed_byte(int);
unsigned char as_byte(int);
short as_short(int);
unsigned short as_unsigned_short(int);
_Bool as_truth(unsigned long);
long long accumulate(unsigned int, long long, unsigned int);
long long advance(long long, long long, unsigned int);
long range_sum(const int *, const int *);
int last_match(const int *, int, int);
void explicit_end(int);
void implicit_end(int);
int value_tick(int);
int read_ticks(void);
void forward_mutable(void *);
void forward_const(const void *);
int same_addresses(int *, const int *);
void descending(int *, int);
void histogram(const unsigned int *, int, unsigned int *);
int leading_byte(unsigned char *);
unsigned long byte_word(const unsigned char *, unsigned int);
void retain_text(char *, const char *);
int check_retained(void);
int check_guards(void);
unsigned long guarded_byte(const unsigned char *, unsigned long);
int byte_order(unsigned char *, const unsigned char *);
int receive_truth(NarrowBool);
NarrowBool pointer_truth(const void *);
int test_truth(const unsigned char *p, int expected) {
    NarrowBool initialized = p;
    _Bool assigned = !expected;
    assigned = p;
    if (initialized != expected) return 38;
    if ((_Bool)p != expected) return 39;
    if (assigned != expected) return 40;
    if (receive_truth(p) != expected) return 41;
    if (pointer_truth(p) != expected) return 43;
    return 0;
}
int test_guards(unsigned char *before, unsigned char *p, const unsigned char *end) {
    if (guarded_byte(0, 0x100000001UL) != 1) return 32;
    if (!p || guarded_byte(p, 0x100000001UL) != 0x100000008UL) return 33;
    if (!(before < p) || before >= p || !(p > before) || p <= before) return 35;
    if (byte_order(before, p) != 3 || byte_order(p, before) != 12) return 36;
    if (byte_order(p, p) != 10 || byte_order(p, end) != 3) return 37;
    return 0;
}
void publish_text(void) { retain_text("A\\0B", ""); }
int check_narrow(int high) {
    if (narrow_args(-97, -128, high + 255, -32768, high + 65535, high,
                    -111, -123, high + 129, -30001, high + 32769, 0) != 2) return 26;
    if (narrow_args(-97, -128, high + 255, -32768, high + 65535, 0,
                    -111, -123, high + 129, -30001, high + 32769, high) != 1) return 27;
    if (as_char(-91) != -91 || as_signed_byte(-127) != -127) return 28;
    if (as_byte(high + 251) != 251) return 29;
    if (as_short(-32767) != -32767 || as_unsigned_short(high + 65533) != 65533) return 30;
    if (as_truth(0x100000000UL) != 1 || as_truth(0) != 0) return 31;
    return 0;
}
int check_elements(void) {
    signed char bytes[] = {11, -127, 13};
    short halves[] = {21, -30001, 23};
    unsigned short words[] = {31, 65533, 33};
    NarrowBool flags[] = {1, 0, 1};
    long long wide[] = {51, -4294967303LL, 53};
    if (!exchange_elements(bytes, halves, words, flags, wide)) return 38;
    if (bytes[0] != 11 || bytes[1] != -99 || bytes[2] != 13) return 39;
    if (halves[0] != 21 || halves[1] != -21003 || halves[2] != 23) return 40;
    if (words[0] != 31 || words[1] != 49155 || words[2] != 33) return 41;
    if (!flags[0] || !flags[1] || !flags[2]) return 43;
    if (wide[0] != 51 || wide[1] != 8589934601LL || wide[2] != 53) return 44;
    return 0;
}
int check_bytes(void) {
    unsigned char packet[] = {23, 128, 0, 255, 17};
    const unsigned char padded[7] = {3, 255, 128, 1};
    if (leading_byte(packet + 3) != 255) return 1;
    if (byte_word(packet + 5, 0) != 0) return 2;
    if (byte_word(packet + 1, 3) != 0x8000ffUL) return 3;
    if (byte_word(padded + 1, 6) != 0xff8001000000UL) return 4;
    return 0;
}
int check_sort(void) {
    int items[] = {-99, 3, 5, -1, 3, 12, 99};
    int expected[] = {-99, 12, 5, 3, 3, -1, 99};
    descending(items + 1, 0);
    if (items[1] != 3 || items[2] != 5) return 1;
    descending(items + 1, 5);
    for (int i = 0; i < 7; ++i)
        if (items[i] != expected[i]) return 2;
    return 0;
}
int check_bins(void) {
    unsigned int samples[] = {2, 3, 0, 1, 1, 3, 3, 0};
    unsigned int bins[] = {73, 7, 5, 3, 1, 61};
    unsigned int expected[] = {73, 8, 7, 3, 4, 61};
    histogram(samples + 1, 0, bins + 1);
    if (bins[4] != 1) return 1;
    histogram(samples + 1, 2, bins + 1);
    if (bins[4] != 2 || bins[1] != 8) return 2;
    histogram(samples + 3, 4, bins + 1);
    for (int i = 0; i < 6; ++i)
        if (bins[i] != expected[i]) return 3;
    return 0;
}
int check_addresses(int *p, const int *q) {
    forward_mutable(p);
    forward_const(q);
    return same_addresses(p, q);
}
int check_ticks(void) {
    explicit_end(1);
    value_tick(3);
    implicit_end(4);
    return read_ticks();
}
unsigned int previous(long long value) {
    if (value < 0) return 0;
    return value - 1;
}
int inspect(const int *p) { return *p; }
int main(void) {
    int values[] = {-7, 2147483647, 11, 2147483645};
    int keys[] = {-15, -3, -3, -3, -3, 18, 99};
    int narrow = check_narrow(65536);
    int elements = check_elements();
    if (elements) return elements;
    int guards = check_guards();
    if (guards) return guards;
    if (narrow) return narrow;
    publish_text();
    if (check_bytes() != 0) return 24;
    if (check_sort() != 0) return 22;
    if (check_bins() != 0) return 23;
    if (check_retained() != 1) return 25;
    if (check_ticks() != 12345) return 20;
    if (check_addresses(values, values + 1) != 1) return 21;
    if (last_match(keys + 7, 0, 99) != -1) return 12;
    if (last_match(keys, 7, -15) != 0) return 13;
    if (last_match(keys, 7, 99) != 6) return 14;
    if (last_match(keys, 7, -3) != 4) return 15;
    if (last_match(keys, 7, 5) != -1) return 16;
    if (last_match(keys, 7, -16) != -1) return 17;
    if (last_match(keys, 7, 100) != -1) return 18;
    if (last_match(keys + 1, 2, -3) != 1) return 19;
    if (range_sum(values + 4, values + 4) != 0) return 8;
    if (range_sum(values, values + 1) != -7) return 9;
    if (range_sum(values + 2, values + 3) != 11) return 10;
    if (range_sum(values, values + 4) - 2147483647 - 2147483647 != 2) return 11;
    if (accumulate(2, -3, 0) / 4 != 2147483646) return 2;
    if (accumulate(1, accumulate(2, -3, 0), 0) - 6 * accumulate(0, 2147483647, 0) != 0) return 3;
    if (accumulate(1, -2147483647, -1) != 2147483647) return 4;
    if (advance(0, 17, 4) != 17) return 5;
    if (advance(1, -7, 4) != -7) return 6;
    if (advance(accumulate(1, 1, 0), 0, -2) - 2 * accumulate(0, 2147483647, 0) != 2) return 7;
    return relay(1, 2, 3, 4, 5, 6, 42);
}
"""
PROVIDER = BOOL_TYPE + """int inspect(const int *);
unsigned int previous(long long);
int value_tick(int);
void void_tick(int);
void save_mutable(void *);
void save_const(const void *);
void restore_mutable(int *);
void restore_const(const int *);
void save_text(char *, const char *);
unsigned long guarded_byte(const unsigned char *p, unsigned long base) {
    unsigned long fallback = base % 2;
    if (!p) return ((fallback));
    return base + p[0];
}
int byte_order(unsigned char *a, const unsigned char *b) {
    return (a < b) + 2 * (a <= b) + 4 * (a > b) + 8 * (a >= b);
}
int exchange_elements(signed char *bytes, short *halves, unsigned short *words,
                      NarrowBool *flags, long long *wide) {
    if (bytes[1] != -127 || halves[1] != -30001 || words[1] != 65533) return 0;
    if (flags[1] || wide[1] != -4294967303LL) return 0;
    bytes[1] = -99;
    halves[1] = -21003;
    words[1] = 49155;
    flags[1] = 0x100000000UL;
    wide[1] = 8589934601LL;
    return 1;
}
int narrow_args(char a, signed char b, unsigned char c, short d, unsigned short e, _Bool reg_flag,
                char g, signed char h, unsigned char i, short j, unsigned short k, NarrowBool stack_flag) {
    if (a != -97 || b != -128 || c != 255 || d != -32768 || e != 65535) return -1;
    if (g != -111 || h != -123 || i != 129 || j != -30001 || k != 32769) return -2;
    return 2 * reg_flag + stack_flag;
}
char as_char(int n) { return n; }
signed char as_signed_byte(int n) { return n; }
unsigned char as_byte(int n) { return n; }
short as_short(int n) { return n; }
unsigned short as_unsigned_short(int n) { return n; }
NarrowBool as_truth(unsigned long n) { return n; }
int receive_truth(NarrowBool flag) { return flag; }
NarrowBool pointer_truth(const void *p) { return p; }
void retain_text(char *p, const char *q) { save_text(p, q); }
int verify_text(const char *p, const char *q) {
    return p[0] == 'A' && p[1] == 0 && p[2] == 'B' && p[3] == 0 && q[0] == 0;
}
int leading_byte(unsigned char *p) { return p[0]; }
unsigned long byte_word(const unsigned char *bytes, unsigned int length) {
    unsigned long word = 0;
    for (unsigned int i = 0; i < length; ++i)
        word = (word << 8) | bytes[i];
    return word;
}
void descending(int *items, int count) {
    for (int next = 1; next < count; ++next) {
        int saved = items[next];
        int hole = next;
        while (hole > 0 && items[hole - 1] < saved) {
            hole[items] = items[hole - 1];
            hole--;
        }
        items[hole] = saved;
    }
}
void histogram(const unsigned int *samples, int count, unsigned int *bins) {
    for (int i = 0; i < count; ++i)
        bins[samples[i]]++;
}
void forward_mutable(void *p) {
    save_mutable(p);
    restore_mutable(p);
}
void forward_const(const void *q) {
    save_const(q);
    restore_const(q);
    return;
}
void explicit_end(int n) {
    void_tick(n);
    value_tick(n + 1);
    return;
}
void implicit_end(int n) {
    value_tick(n);
    void_tick(n + 1);
}
long long accumulate(unsigned int count, long long seed, unsigned int term) {
    if (count == 0) return seed;
    return previous(term) + accumulate(count - 1, seed, term);
}
long long advance(long long count, long long seed, unsigned int step) {
    if (seed < 0) return seed;
    while (count) {
        step = step + 1;
        seed = seed + step;
        count = count / 65536;
    }
    return seed;
}
long range_sum(const int *first, const int *last) {
    long total = 0;
    while (first != last) total += *first++;
    return total;
}
int last_match(const int *base, int count, int key) {
    int low = 0;
    int high = count;
    while (low < high) {
        int mid = low + (high - low) / 2;
        if (key < mid[base])
            high = mid;
        else
            low = mid + 1;
    }
    if (low != 0 && base[low - 1] == key) return low - 1;
    return -1;
}
int relay(int a, int b, int c, int d, int e, int f, int g) {
    int stored = g;
    if (a + 2*b + 3*c + 4*d + 5*e + 6*f != 91) return 1;
    return inspect(&stored);
}
"""


# N3096 §§6.3.2.2, 6.8.3, 6.8.6.4 and 6.9.1 (#3816, #3843, #3998).
# Keep the observation in a separate peer object. Every full expression
# in check_ticks contributes digits even for a discarded integer result.
# N3096 §6.3.2.3. Compare both forwarded pointers to distinct live elements.
# N3096 §§6.5.3.3, 6.8.4.1 and 6.8.6.4 (#3928). In the system-linked
# executable, exercise both sides of the ABI with a live nonnull pointer
# whose low 32 bits are zero. The native freestanding link needs no libc.
# N3096 §6.5.8 (#4118). Compare adjacent bytes across that boundary in
# one mapping, then compare to the one-past pointer without loading it.
# N3096 §§6.3.1.2, 6.5.2.2, 6.5.4, 6.5.16.1, 6.7.10 and 6.8.6.4 (#4176).
# Supply both pointers from a separate object so neither the null nor
# the high-address truth value is known when compiling the conversions.
HOOKS = """#ifdef HIGH_ADDRESS
#define _GNU_SOURCE
#include <sys/mman.h>
#endif
int test_guards(unsigned char *, unsigned char *, const unsigned char *);
int test_truth(const unsigned char *, int);
static int check_mapping(unsigned char *before, unsigned char *p, const unsigned char *end) {
    int result = test_truth(0, 0);
    if (result) return result;
    result = test_truth(p, 1);
    if (result) return result;
    return test_guards(before, p, end);
}
int check_guards(void) {
#ifdef HIGH_ADDRESS
    // Give Linux a hint only. Never replace an existing mapping.
    for (unsigned long high = 1; high <= 16; ++high) {
        unsigned long boundary = high << 32;
        unsigned char *base = mmap((void *)(boundary - 4096), 8192, PROT_READ | PROT_WRITE,
                                   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (base == MAP_FAILED) continue;
        if (base && (unsigned long)(base + 4096) == boundary) {
            base[4096] = 7;
            int result = check_mapping(base + 4095, base + 4096, base + 8192);
            munmap(base, 8192);
            return result;
        }
        munmap(base, 8192);
    }
    return 34;
#else
    unsigned char bytes[2] = {0, 7};
    return check_mapping(bytes, bytes + 1, bytes + 2);
#endif
}
static unsigned int ticks;
void void_tick(int digit) { ticks = ticks * 10 + digit; }
int value_tick(int digit) {
    ticks = ticks * 10 + digit;
    return 99;
}
int read_ticks(void) { return ticks; }
int verify_text(const char *, const char *);
static const char *saved_text;
static const char *saved_empty;
void save_text(char *p, const char *q) {
    saved_text = p;
    saved_empty = q;
}
int check_retained(void) {
    return saved_text && saved_empty && verify_text(saved_text, saved_empty);
}
static void *saved_mutable;
static const void *saved_const;
static int *restored_mutable;
static const int *restored_const;
void restore_mutable(int *p) { restored_mutable = p; }
void restore_const(const int *q) { restored_const = q; }
void save_mutable(void *p) { saved_mutable = p; }
void save_const(const void *q) { saved_const = q; }
int same_addresses(int *p, const int *q) {
    return saved_mutable == p && saved_const == q &&
           restored_mutable == p && restored_const == q;
}
"""


def peers(host):
    # Match the C23 driver's oracle settings. The bootstrap lane can have
    # only a host C compiler with the provisional spelling of the standard.
    found = {}
    for var, name in (('YCXX_GCC', 'gcc-16'), ('YCXX_CLANG', 'clang-23')):
        compiler = shutil.which(os.environ.get(var) or name)
        if compiler:
            found[Path(compiler).resolve()] = (compiler, '-std=c23')
        elif os.environ.get(var):
            raise AssertionError(f'{var}={os.environ[var]} is not executable')
        else:
            print(f'{name} unavailable')
    if not found:
        yield host, '-std=c2x'
    yield from found.values()


def native(work, *args):
    return subprocess.run(args, cwd=work, check=True, capture_output=True, text=True, timeout=30).stdout


def symbols(work, readelf, owner):
    caller = ('inspect', 'previous')
    provider = ('relay', 'accumulate', 'advance', 'range_sum', 'last_match',
                'explicit_end', 'implicit_end', 'forward_mutable', 'forward_const', 'descending', 'histogram',
                'leading_byte', 'byte_word', 'retain_text', 'narrow_args', 'as_char', 'as_signed_byte',
                'as_byte', 'as_short', 'as_unsigned_short', 'as_truth', 'guarded_byte', 'byte_order',
                'exchange_elements', 'receive_truth', 'pointer_truth')
    for part, defined, imported in (
        ('caller', (*caller, 'test_guards', 'test_truth'),
         (*provider, 'value_tick', 'read_ticks', 'same_addresses', 'check_retained', 'check_guards')),
        ('provider', (*provider, 'verify_text'), (*caller, 'value_tick', 'void_tick', 'save_mutable', 'save_const',
                                                      'restore_mutable', 'restore_const', 'save_text')),
    ):
        rows = native(work, readelf, '-Ws', f'{owner}-{part}.o').splitlines()
        for name in (*defined, *imported):
            external = name in imported
            entry, = [row.split() for row in rows if row.split()[-1:] == [name]]
            assert entry[4] == 'GLOBAL' and (entry[6] == 'UND') == external, (owner, part, entry)


# N3096 §§6.2.2, 6.2.4 and 6.9.2 (#4114). The same header gives each
# translation unit its own object. A later extern keeps that linkage.
INTERNAL_CONSUMER = """extern "C" {
int read_left(void);
int read_right(void);
void write_left(int);
void write_right(int);
int *left;
int *right;
void save_left(int *p) { left = p; }
void save_right(int *p) { right = p; }
}
int main() {
    int initial = read_left();
    if (read_right() != initial || !left || !right || left == right) return 1;
    int *a = left;
    int *b = right;
    if (*a != initial || *b != initial) return 2;
    write_left(31);
    if (*a != 31 || read_right() != initial) return 3;
    write_right(19);
    if (*b != 19 || read_left() != 31) return 4;
    *a = 12;
    *b = 30;
    if (read_left() != 12 || read_right() != 30 || left != a || right != b) return 5;
    return initial + 42;
}
"""


def compile_c_object(world, part, profile='spec'):
    work = world.scope
    obj = work / f'ycxx-{part}.o'
    args = [TARGET, '-std=c23', f'-fcompat={profile}', '-nostdinc', '-c', f'{part}.c', '-o', obj.name]
    for env in (world.cold, world.daemon):
        obj.unlink(missing_ok=True)
        result = world.cxx(args, work, env)
        assert result == (0, b'', b''), (args, result)
        if env is world.cold:
            reference = obj.read_bytes()
        else:
            assert obj.read_bytes() == reference, (part, profile)
    return obj


# N3096 §§6.2.7p3–4, 6.7.6.2p6 and 6.9.2p2,p5 (#3790, #3789).
# Complete a tentative definition with one element only if the composite
# type still has no bound. Keep the same source and output paths across edits.
def array_definitions(world, readelf):
    work = world.scope
    providers = {}
    declared = 'extern int rows[];\nextern int rows[];\n'
    single = 'extern int rows[];\nint rows[];\nextern int rows[];\n'
    four = 'int rows[];\nextern int rows[4];\n'
    # N3096 §§6.7.10p2,4,11 and 6.9.2p1 (#3828). Empty initialization
    # defines the array, including when only the prior declaration has a bound.
    small = 'int rows[3] = {};\n'
    large = 'int rows[5] = {};\n'
    composite = 'extern unsigned int rows[4];\nunsigned int rows[] = {};\n'
    edits = [
        (declared, 0), (single, 1), (declared, 0), (single, 1),
        ('extern int rows[3];\nextern int rows[];\n', 0),
        ('extern int rows[3];\nint rows[];\n', 3),
        ('int rows[];\nextern int rows[3];\n', 3),
        (four, 4),
        ('int rows[5];\nint rows[5];\n', 5),
        ('int rows[];\nextern int rows[32];\n', 32),
        (four, 4), (single, 1),
        (small, 3), (composite, 4), (large, 5), (declared, 0), (composite, 4),
    ]
    for profile in ('spec', 'gcc', 'clang'):
        original = {}
        for text, count in edits:
            (work / 'rows.c').write_text(text)
            obj = compile_c_object(world, 'rows', profile)
            image = obj.read_bytes()
            original.setdefault(text, image)
            assert image == original[text], (profile, text)
            rows = native(work, readelf, '-Ws', obj.name).splitlines()
            entries = [row.split() for row in rows if row.split()[-1:] == ['rows']]
            if not count:
                assert not entries, (profile, text, entries)
                continue
            symbol, = entries
            size = 4 * count
            if int(symbol[1], 16) != 0 or symbol[2:6] != [str(size), 'OBJECT', 'GLOBAL', 'DEFAULT']:
                raise AssertionError((profile, text, symbol))
            sections = native(work, readelf, '-WS', obj.name).splitlines()
            section, = [line.partition(']')[2].split() for line in sections
                        if line.partition(']')[0].strip(' [') == symbol[6]]
            # AMD64 psABI §3.1.2 increases variable alignment, not object size.
            if section[:2] != ['.bss', 'NOBITS'] or int(section[4], 16) != size:
                raise AssertionError((profile, text, section))
            alignment = int(section[-1])
            assert (alignment >= 16 if size >= 16 else alignment == 4), (profile, text, section)
            # Only link verified YCXX definitions. Clang 23 can emit one int
            # when the bound first appears on the later extern declaration.
            if text in (single, four, small, large, composite):
                kind = 'unsigned' if text == composite else 'int'
                provider = f'rows-{profile}-{kind}-{count}.o'
                (work / provider).write_bytes(image)
                providers[profile, kind, count] = provider
    return providers


def consume_arrays(world, compiler, standard, flags, providers):
    work = world.scope
    # Force a fresh load after the store even under peer optimization.
    (work / 'read-rows.c').write_text('''extern ELEMENT rows[];
int main(void) {
    volatile ELEMENT *p = rows;
    for (int i = 0; i < COUNT; ++i) {
        if (p[i] != 0) return 1;
        p[i] = 42 + i;
    }
    for (int i = 0; i < COUNT; ++i)
        if (p[i] != (ELEMENT)(42 + i)) return 2;
    return 42;
}
''')
    for kind, count in (('int', 1), ('int', 4), ('int', 3), ('int', 5), ('unsigned', 4)):
        native(work, compiler, standard, '-O2', '-pedantic-errors', '-fPIE', *flags,
               f'-DELEMENT={kind}', f'-DCOUNT={count}', '-c', 'read-rows.c', '-o', 'read-rows.o')
        for profile in ('spec', 'gcc', 'clang'):
            inputs = [providers[profile, kind, count], 'read-rows.o']
            native(work, compiler, '-no-pie', *inputs, '-o', 'system')
            execute(work / 'system', 42)
            driver_image(world, work, profile, ['-nostdlib', *inputs], work / 'native')
            execute(work / 'native', 42)


def unsigned_word_provider(world, compiler, standard, readelf):
    # AMD64 psABI §4.4.1 (#4334). Check the actual unsigned word relocation
    # before linking. A signed word (R_X86_64_32S) exercises a different rule.
    work = world.scope
    (work / 'row.c').write_text('int *row(void) { static int a[2] = {7, 25}; return a; }\n')
    (work / 'row-consumer.cpp').write_text('''extern "C" int *row();
int main() {
    int *p = row();
    if (p[0] != 7 || p[1] != 25) return 1;
    p[1] += 10;
    int *q = row();
    if (q != p || q[1] != 35) return 2;
    return q[0] + q[1];
}
''')
    for level in ('-O0', '-O2'):
        native(work, compiler, standard, level, '-pedantic-errors', '-fno-lto', '-fno-pie',
               '-c', 'row.c', '-o', 'row.o')
        relocations = native(work, readelf, '-Wr', 'row.o')
        assert 'R_X86_64_32' in relocations.split(), (compiler, level, relocations)
        native(work, compiler, '-std=c++17', '-no-pie', 'row-consumer.cpp', 'row.o', '-o', 'row-system')
        execute(work / 'row-system', 42)
        for profile in ('spec', 'gcc', 'clang'):
            driver_image(world, work, profile, ['-nostdlib', 'row-consumer.cpp', 'row.o'], work / 'row-native')
            execute(work / 'row-native', 42)


def internal_objects(world, compiler, standard, flags, readelf):
    work = world.scope
    (work / 'consumer.cpp').write_text(INTERNAL_CONSUMER)
    # Both GCC and Clang select C++ for .cpp even through the C driver.
    # Keep a PC-relative control for static objects. No C++ runtime is needed.
    native(work, compiler, '-std=c++17', '-fPIE', *flags, '-c', 'consumer.cpp', '-o', 'consumer.o')
    for side in ('left', 'right'):
        (work / f'{side}.c').write_text(f"""#include "counter.h"
extern int counter;
void save_{side}(int *);
int read_{side}(void) {{ save_{side}(&counter); return counter; }}
void write_{side}(int value) {{ counter = value; }}
""")
    for declaration, status in (('static int counter;', 42), ('static int counter = 7;', 49)):
        (work / 'counter.h').write_text(declaration + '\n')
        check_counters(world, compiler, standard, flags, readelf, status, block=False)

    # N3096 §§6.2.2p6, 6.2.4p3 (#4117). One block declaration at the
    # same header location supplies distinct storage in each C unit.
    for side in ('left', 'right'):
        (work / f'{side}.c').write_text(f"""#define ACCESS access_{side}
#define SAVE save_{side}
#include "counter.h"
int read_{side}(void) {{ return ACCESS(0, 0); }}
void write_{side}(int value) {{ ACCESS(1, value); }}
""")
    for initializer, status in (('', 42), (' = 3 * 5', 57), ('', 42)):
        (work / 'counter.h').write_text(f"""void SAVE(int *);
int ACCESS(int write, int value) {{
    static int counter{initializer};
    if (write) counter = value;
    SAVE(&counter);
    return counter;
}}
""")
        check_counters(world, compiler, standard, flags, readelf, status, block=True)


def check_counters(world, compiler, standard, flags, readelf, status, *, block):
    work = world.scope
    for side in ('left', 'right'):
        source = f'{side}.c'
        native(work, compiler, standard, '-pedantic-errors', '-fPIE', *flags,
               '-c', source, '-o', f'peer-{side}.o')
        compile_c_object(world, side)
    for owner in ('ycxx', 'peer'):
        inputs = [f'{owner}-left.o', f'{owner}-right.o']
        for obj in inputs:
            rows = native(work, readelf, '-Ws', obj).splitlines()
            # Each input defines only one object. Block statics have no
            # portable symbol spelling, unlike the file-scope control.
            entry, = [row.split() for row in rows if row.split()[3:4] == ['OBJECT']]
            if not block:
                assert entry[-1] == 'counter', (obj, entry)
            assert entry[4] == 'LOCAL' and entry[6].isdigit(), (obj, entry)
        driver_image(world, work, 'spec', ['-nostdlib', *inputs, 'consumer.o'], work / 'internal')
        execute(work / 'internal', status)


# N3096 6.5.16.2p1 (#4176) excludes pointer RHS operands. Both peers
# extend += to convert the sum back to bool. The largest sum is one past.
BOOL_COMPOUND = """static int check(bool b, const int *p) {
    bool flags[2] = {}; flags[0] = b;
    int i = 0;
    bool result = (flags[i++] += p);
    if (i != 1 || !result || !flags[0] || flags[1]) return 1;
    if ((b += p) != 1 || !b) return 2;
    return 0;
}

int main(void) {
    int items[] = {0, 0};
    if (check(false, items)) return 1;
    if (check(true, items + 1)) return 2;
    return 0;
}
"""


def bool_compound(world):
    work = world.scope
    source = work / 'bool-compound.c'
    source.write_text(BOOL_COMPOUND)
    column = BOOL_COMPOUND.splitlines()[3].index('+=') + 1
    location = f'{source.name}:4:{column}: error:'.encode()
    # Change only the profile. Resident reuse must preserve the constraint.
    for profile in ('spec', 'gcc', 'spec', 'clang', 'spec'):
        args = [TARGET, '-std=c23', f'-fcompat={profile}', '-nostdinc', '-fsyntax-only', source.name]
        cold = world.cxx(args, work, world.cold)
        warm = world.cxx(args, work, world.daemon)
        assert cold == warm, (profile, cold, warm)
        if profile == 'spec':
            status, stdout, stderr = cold
            assert status == 1 and not stdout and location in stderr, cold
            continue
        assert cold == (0, b'', b''), (profile, cold)
        image = work / 'bool-compound'
        driver_image(world, work, profile, ['-std=c23', source.name], image)
        execute(image, 0)


def check(world, host, readelf):
    work = world.scope
    (work / 'caller.c').write_text(CALLER)
    (work / 'provider.c').write_text(PROVIDER)
    (work / 'hooks.c').write_text(HOOKS)
    for part in ('caller', 'provider'):
        compile_c_object(world, part)
    pid = world.pid()
    symbols(work, readelf, 'ycxx')
    bool_compound(world)
    providers = array_definitions(world, readelf)
    for compiler, standard in peers(host):
        version = native(work, compiler, '--version').splitlines()[0]
        print(compiler, version, flush=True)
        # The native ELF reader does not ingest Clang's .llvm_addrsig metadata (#489).
        flags = ['-fno-addrsig'] if 'clang' in version.lower() else []
        if standard == '-std=c23':
            native(work, compiler, standard, '-pedantic-errors', '-O2', 'bool-compound.c',
                   '-o', 'peer-bool-compound')
            execute(work / 'peer-bool-compound', 0)
        consume_arrays(world, compiler, standard, flags, providers)
        internal_objects(world, compiler, standard, flags, readelf)
        if standard == '-std=c23' and 'clang' not in version.lower():
            unsigned_word_provider(world, compiler, standard, readelf)
        for level in ('-O0', '-O2'):
            cc = [compiler, standard, level, '-pedantic-errors', '-fno-lto', '-fno-pie', *flags]
            for part in ('caller', 'provider', 'hooks'):
                native(work, *cc, '-c', f'{part}.c', '-o', f'peer-{part}.o')
            native(work, *cc, '-DHIGH_ADDRESS', '-c', 'hooks.c', '-o', 'mapped-hooks.o')
            symbols(work, readelf, 'peer')
            # Keep the non-PIE system control and compare both linkers
            # on the same PC-relative caller. Both outputs remain non-PIE.
            native(work, compiler, standard, level, '-pedantic-errors', '-fno-lto', '-fPIE', *flags,
                   '-c', 'caller.c', '-o', 'relative-caller.o')
            for caller, provider in (('ycxx', 'peer'), ('peer', 'ycxx')):
                inputs = [f'{caller}-caller.o', f'{provider}-provider.o']
                print(level, *inputs, flush=True)
                native(work, compiler, '-no-pie', *inputs, 'mapped-hooks.o', '-o', 'system')
                execute(work / 'system', 42)
                inputs.append('peer-hooks.o')
                if caller == 'peer':
                    inputs[0] = 'relative-caller.o'
                native(work, compiler, '-no-pie', *inputs, '-o', 'relative-system')
                execute(work / 'relative-system', 42)
                driver_image(world, work, 'spec', ['-nostdlib', *inputs], work / 'native')
                execute(work / 'native', 42)
    world.same_daemon('C23 native peer objects', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check(world, *sys.argv[2:])
    finally:
        world.close()
    sys.exit(bool(failures))
