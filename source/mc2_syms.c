/* mc2_syms.c -- imports the 1.1.5 (GloftBPHM) engine needs that the runtime's
 * generated table does not carry.
 *
 * The 1.1.5 library links a newer libc++ that initialises the C++ locale at
 * static-constructor time: it formats its own time strings, so it pulls in the
 * wide-character set (wmemcpy, wcscmp, iswdigit, towlower ...) plus a few
 * helpers the older builds never referenced. Without them the loader leaves
 * the relocations at 0 and the very first constructor jumps through one of
 * those slots -- which is exactly the crash it produced, inside
 * _Locale_impl::make_classic_locale, with the program counter in unmapped
 * memory.
 *
 * They are listed here rather than added to the generated table because they
 * are this port's business, not the runtime's: the runtime's own list is
 * generated from what the 1.0.0/1.0.5 builds import.
 *
 * Newlib already implements all of them, so each entry is the plain function.
 * MIT.
 */
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <unistd.h>
#include <wchar.h>
#include <wctype.h>

#include "so_util.h"

/* libgcc's double -> long long helper, which the ARM EABI names. */
extern long long __aeabi_d2lz(double);

const DynLibFunction port_imports[] = {
    /* wide-character strings */
    {"wcscmp", (uintptr_t)wcscmp},
    {"wcsncpy", (uintptr_t)wcsncpy},
    {"wcslen", (uintptr_t)wcslen},
    {"wmemset", (uintptr_t)wmemset},
    {"wmemcpy", (uintptr_t)wmemcpy},
    {"wmemmove", (uintptr_t)wmemmove},
    {"wmemcmp", (uintptr_t)wmemcmp},
    /* wide-character classification (libc++'s ctype<wchar_t>) */
    {"iswalpha", (uintptr_t)iswalpha},
    {"iswcntrl", (uintptr_t)iswcntrl},
    {"iswdigit", (uintptr_t)iswdigit},
    {"iswlower", (uintptr_t)iswlower},
    {"iswprint", (uintptr_t)iswprint},
    {"iswpunct", (uintptr_t)iswpunct},
    {"iswspace", (uintptr_t)iswspace},
    {"iswupper", (uintptr_t)iswupper},
    {"iswxdigit", (uintptr_t)iswxdigit},
    {"towlower", (uintptr_t)towlower},
    {"towupper", (uintptr_t)towupper},
    /* the rest of what 1.1.5 added */
    {"ldexpf", (uintptr_t)ldexpf},
    {"sleep", (uintptr_t)sleep},
    {"sched_yield", (uintptr_t)sched_yield},
    {"pthread_mutex_trylock", (uintptr_t)pthread_mutex_trylock},
    {"__aeabi_d2lz", (uintptr_t)__aeabi_d2lz},
};

const int port_imports_count = (int)(sizeof port_imports / sizeof port_imports[0]);
