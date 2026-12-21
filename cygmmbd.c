/*
 * cygmmbd.c - Cygwin wrapper for MakeMKV's native libmmbd64.dll
 *
 * libbluray built for Cygwin passes POSIX device paths such as "/dev/sr0"
 * to aacs_open_device() / aacs_open() / aacs_open2() / mmbd_open().
 * The native Windows libmmbd64.dll cannot open those paths; it needs a
 * Windows device path such as "\\.\CdRom0".
 *
 * This DLL exports the same API as libmmbd64.dll, converts the path
 * arguments, and forwards every call to the real libmmbd64.dll, which is
 * loaded dynamically with LoadLibraryW()/GetProcAddress().
 *
 * Build with 64-bit Cygwin gcc; see Makefile.
 */

#ifndef __CYGWIN__
#error "cygmmbd.c must be built as a Cygwin DLL (use Cygwin gcc)."
#endif
#if !defined(__x86_64__)
#error "cygmmbd is for 64-bit Cygwin because it wraps libmmbd64.dll."
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <sys/cygwin.h>

#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CYGMMBD_API __declspec(dllexport)

/* Size of the stack buffers used for converted Windows paths. */
#define CYGMMBD_PATH_BUF 8192

/* ------------------------------------------------------------------ */
/* Public opaque types (compatible with libmmbd / libaacs / libbdplus) */
/* ------------------------------------------------------------------ */

typedef struct aacs AACS;
typedef struct _BDPLUS_CTX BDPLUS_CTX;
typedef struct _BDPLUS_CTX BDPLUS_ST;
typedef struct _mm_bd_context MMBD;
struct aacs_basic_cci;

typedef struct {
    uint16_t range;
    uint8_t  id[6];
} AACS_RL_ENTRY;

typedef void (__cdecl *mmbd_output_proc_t)(void *user_context, uint32_t flags,
                                            const char *utf8_message,
                                            const uint16_t *utf16_message);

/* ------------------------------------------------------------------ */
/* Underlying libmmbd64.dll function table                            */
/* ------------------------------------------------------------------ */

typedef struct real_api {
    /* mmbd API */
    const char * (__cdecl *mmbd_get_version_string)(void);
    MMBD *       (__cdecl *mmbd_create_context)(void *, mmbd_output_proc_t, const char *[]);
    void         (__cdecl *mmbd_destroy_context)(MMBD *);
    int          (__cdecl *mmbd_open)(MMBD *, const char *);
    int          (__cdecl *mmbd_close)(MMBD *);
    unsigned int (__cdecl *mmbd_get_mkb_version)(MMBD *);
    const uint8_t *( __cdecl *mmbd_get_disc_id)(MMBD *);
    int          (__cdecl *mmbd_decrypt_unit)(MMBD *, uint32_t, uint64_t, uint8_t *);
    int          (__cdecl *mmbd_get_busenc)(MMBD *);

    /* libaacs-compatible API */
    void         (__cdecl *aacs_get_version)(int *, int *, int *);
    AACS *       (__cdecl *aacs_init)(void);
    AACS *       (__cdecl *aacs_open)(const char *, const char *);
    AACS *       (__cdecl *aacs_open2)(const char *, const char *, int *);
    int          (__cdecl *aacs_open_device)(AACS *, const char *, const char *);
    void         (__cdecl *aacs_close)(AACS *);
    void         (__cdecl *aacs_select_title)(AACS *, uint32_t);
    int          (__cdecl *aacs_decrypt_unit)(AACS *, uint8_t *);
    int          (__cdecl *aacs_decrypt_bus)(AACS *, uint8_t *);
    int          (__cdecl *aacs_get_mkb_version)(AACS *);
    const uint8_t *( __cdecl *aacs_get_disc_id)(AACS *);
    const uint8_t *( __cdecl *aacs_get_vid)(AACS *);
    const uint8_t *( __cdecl *aacs_get_pmsn)(AACS *);
    const uint8_t *( __cdecl *aacs_get_mk)(AACS *);
    const uint8_t *( __cdecl *aacs_get_content_cert_id)(AACS *);
    const uint8_t *( __cdecl *aacs_get_bdj_root_cert_hash)(AACS *);
    void         (__cdecl *aacs_set_fopen)(AACS *, void *, void *);
    void *       (__cdecl *aacs_register_file)(void *);
    AACS_RL_ENTRY *( __cdecl *aacs_get_hrl)(int *, int *);
    AACS_RL_ENTRY *( __cdecl *aacs_get_drl)(int *, int *);
    void         (__cdecl *aacs_free_rl)(AACS_RL_ENTRY **);
    const uint8_t *( __cdecl *aacs_get_device_binding_id)(AACS *);
    const uint8_t *( __cdecl *aacs_get_device_nonce)(AACS *);
    uint32_t     (__cdecl *aacs_get_bus_encryption)(AACS *);
    struct aacs_basic_cci *( __cdecl *aacs_get_basic_cci)(AACS *, uint32_t);

    /* libbdplus-compatible API */
    BDPLUS_CTX * (__cdecl *bdplus_init)(const char *, const char *, const uint8_t *);
    int          (__cdecl *bdplus_free)(BDPLUS_CTX *);
    int          (__cdecl *bdplus_set_title)(BDPLUS_CTX *, uint32_t);
    int          (__cdecl *bdplus_seek)(BDPLUS_CTX *, uint64_t);
    int          (__cdecl *bdplus_fixup)(BDPLUS_CTX *, size_t, uint8_t *);
    int          (__cdecl *bdplus_mmap)(BDPLUS_CTX *, uint32_t, void *);
    int          (__cdecl *bdplus_psr)(BDPLUS_CTX *, void *, void *, void *);
    int          (__cdecl *bdplus_event)(BDPLUS_CTX *, uint32_t, uint32_t, uint32_t);
    int          (__cdecl *bdplus_start)(BDPLUS_CTX *);
    BDPLUS_ST *  (__cdecl *bdplus_m2ts)(BDPLUS_CTX *, uint32_t);
    int          (__cdecl *bdplus_m2ts_close)(BDPLUS_ST *);
    int          (__cdecl *bdplus_set_mk)(BDPLUS_CTX *, const uint8_t *);
    int          (__cdecl *bdplus_get_code_gen)(BDPLUS_CTX *);
    int          (__cdecl *bdplus_get_code_date)(BDPLUS_CTX *);
    void         (__cdecl *bdplus_set_fopen)(BDPLUS_CTX *, void *, void *);
} real_api_t;

/* ------------------------------------------------------------------ */
/* Exported function prototypes                                       */
/* ------------------------------------------------------------------ */

#ifdef __cplusplus
extern "C" {
#endif

/* mmbd API */
CYGMMBD_API const char * __cdecl mmbd_get_version_string(void);
CYGMMBD_API MMBD * __cdecl mmbd_create_context(void *user_context,
                                               mmbd_output_proc_t output_proc,
                                               const char *argp[]);
CYGMMBD_API void __cdecl mmbd_destroy_context(MMBD *mmbd);
CYGMMBD_API int __cdecl mmbd_open(MMBD *mmbd, const char *locator);
CYGMMBD_API int __cdecl mmbd_close(MMBD *mmbd);
CYGMMBD_API unsigned int __cdecl mmbd_get_mkb_version(MMBD *mmbd);
CYGMMBD_API const uint8_t * __cdecl mmbd_get_disc_id(MMBD *mmbd);
CYGMMBD_API int __cdecl mmbd_decrypt_unit(MMBD *mmbd, uint32_t name_flags,
                                           uint64_t file_offset, uint8_t *buf);
CYGMMBD_API int __cdecl mmbd_get_busenc(MMBD *mmbd);

/* libaacs-compatible API */
CYGMMBD_API void __cdecl aacs_get_version(int *major, int *minor, int *micro);
CYGMMBD_API AACS * __cdecl aacs_init(void);
CYGMMBD_API AACS * __cdecl aacs_open(const char *path, const char *keyfile_path);
CYGMMBD_API AACS * __cdecl aacs_open2(const char *path, const char *keyfile_path,
                                       int *error_code);
CYGMMBD_API int __cdecl aacs_open_device(AACS *aacs, const char *path,
                                         const char *keyfile_path);
CYGMMBD_API void __cdecl aacs_close(AACS *aacs);
CYGMMBD_API void __cdecl aacs_select_title(AACS *aacs, uint32_t title);
CYGMMBD_API int __cdecl aacs_decrypt_unit(AACS *aacs, uint8_t *buf);
CYGMMBD_API int __cdecl aacs_decrypt_bus(AACS *aacs, uint8_t *buf);
CYGMMBD_API int __cdecl aacs_get_mkb_version(AACS *aacs);
CYGMMBD_API const uint8_t * __cdecl aacs_get_disc_id(AACS *aacs);
CYGMMBD_API const uint8_t * __cdecl aacs_get_vid(AACS *aacs);
CYGMMBD_API const uint8_t * __cdecl aacs_get_pmsn(AACS *aacs);
CYGMMBD_API const uint8_t * __cdecl aacs_get_mk(AACS *aacs);
CYGMMBD_API const uint8_t * __cdecl aacs_get_content_cert_id(AACS *aacs);
CYGMMBD_API const uint8_t * __cdecl aacs_get_bdj_root_cert_hash(AACS *aacs);
CYGMMBD_API void __cdecl aacs_set_fopen(AACS *aacs, void *handle, void *p);
CYGMMBD_API void * __cdecl aacs_register_file(void *p);
CYGMMBD_API AACS_RL_ENTRY * __cdecl aacs_get_hrl(int *num_entries, int *mkb_version);
CYGMMBD_API AACS_RL_ENTRY * __cdecl aacs_get_drl(int *num_entries, int *mkb_version);
CYGMMBD_API void __cdecl aacs_free_rl(AACS_RL_ENTRY **rl);
CYGMMBD_API const uint8_t * __cdecl aacs_get_device_binding_id(AACS *aacs);
CYGMMBD_API const uint8_t * __cdecl aacs_get_device_nonce(AACS *aacs);
CYGMMBD_API uint32_t __cdecl aacs_get_bus_encryption(AACS *aacs);
CYGMMBD_API struct aacs_basic_cci * __cdecl aacs_get_basic_cci(AACS *aacs,
                                                               uint32_t title);

/* libbdplus-compatible API */
CYGMMBD_API BDPLUS_CTX * __cdecl bdplus_init(const char *path,
                                             const char *keyfile_path,
                                             const uint8_t *aacs_vid);
CYGMMBD_API int __cdecl bdplus_free(BDPLUS_CTX *ctx);
CYGMMBD_API int __cdecl bdplus_set_title(BDPLUS_CTX *ctx, uint32_t clip_id);
CYGMMBD_API int __cdecl bdplus_seek(BDPLUS_CTX *ctx, uint64_t offset);
CYGMMBD_API int __cdecl bdplus_fixup(BDPLUS_CTX *ctx, size_t len, uint8_t *buffer);
CYGMMBD_API int __cdecl bdplus_mmap(BDPLUS_CTX *ctx, uint32_t region_id, void *mem);
CYGMMBD_API int __cdecl bdplus_psr(BDPLUS_CTX *ctx, void *regs, void *read, void *write);
CYGMMBD_API int __cdecl bdplus_event(BDPLUS_CTX *ctx, uint32_t event,
                                     uint32_t param1, uint32_t param2);
CYGMMBD_API int __cdecl bdplus_start(BDPLUS_CTX *ctx);
CYGMMBD_API BDPLUS_ST * __cdecl bdplus_m2ts(BDPLUS_CTX *ctx, uint32_t clip_id);
CYGMMBD_API int __cdecl bdplus_m2ts_close(BDPLUS_ST *st);
CYGMMBD_API int __cdecl bdplus_set_mk(BDPLUS_CTX *ctx, const uint8_t *aacs_mk);
CYGMMBD_API int __cdecl bdplus_get_code_gen(BDPLUS_CTX *ctx);
CYGMMBD_API int __cdecl bdplus_get_code_date(BDPLUS_CTX *ctx);
CYGMMBD_API void __cdecl bdplus_set_fopen(BDPLUS_CTX *ctx, void *handle, void *p);

#ifdef __cplusplus
}
#endif

/* ------------------------------------------------------------------ */
/* Debug logging                                                      */
/* ------------------------------------------------------------------ */

static int debug_enabled(void)
{
    const char *v = getenv("CYGMMBD_DEBUG");
    return v && *v && strcmp(v, "0") != 0;
}

static void debug_log(const char *fmt, ...)
{
    va_list ap;

    if (!debug_enabled()) {
        return;
    }

    fputs("cygmmbd: ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    fflush(stderr);
}

static void debug_path(const char *func, const char *before, const char *after)
{
    if (!before || !debug_enabled()) {
        return;
    }

    if (before != after) {
        fprintf(stderr, "cygmmbd: %s: \"%s\" -> \"%s\"\n", func,
                before, after ? after : "(null)");
    } else {
        fprintf(stderr, "cygmmbd: %s: \"%s\" (unchanged)\n", func, before);
    }
    fflush(stderr);
}

/* ------------------------------------------------------------------ */
/* Path conversion                                                    */
/* ------------------------------------------------------------------ */

static int ascii_is_alpha(unsigned char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

static int is_windows_path(const char *path)
{
    unsigned char c0;

    if (!path || !*path) {
        return 0;
    }
    c0 = (unsigned char)path[0];
    if (c0 == '\\') {
        return 1;                       /* \\.\CdRom0, \\?\..., UNC */
    }
    if (ascii_is_alpha(c0) && path[1] == ':') {
        return 1;                       /* C:\... or C:/... */
    }
    return 0;
}

/*
 * Convert "/dev/srN" or "/dev/scdN" to the Cygwin CD-ROM index N.
 * Cygwin's POSIX-to-NT device mapping is fixed:
 *   /dev/sr0 and /dev/scd0 -> \device\cdrom0
 *   /dev/sr1 and /dev/scd1 -> \device\cdrom1 ...
 * Returns 1 on success and stores N in *index.
 */
static int parse_cdrom_device(const char *path, int *index)
{
    const char *p;
    int n = 0;

    if (strncmp(path, "/dev/sr", 7) == 0) {
        p = path + 7;
    } else if (strncmp(path, "/dev/scd", 8) == 0) {
        p = path + 8;
    } else {
        return 0;
    }

    if (*p == '\0') {
        return 0;
    }
    while (*p) {
        if (*p < '0' || *p > '9') {
            return 0;
        }
        n = n * 10 + (*p - '0');
        if (n > 15) {                   /* Cygwin defines sr0..sr15 */
            return 0;
        }
        ++p;
    }

    *index = n;
    return 1;
}

/*
 * Find the Windows drive letter (for example "E:") whose NT device is
 * "\Device\CdRomN".  MakeMKV/libmmbd recognizes "E:" as a drive, while
 * "\\.\CdRomN" is not accepted as a device locator by its engine.
 */
static int find_cdrom_drive_letter(int index, char *drive_letter)
{
    static const wchar_t prefix[] = L"\\Device\\CdRom";
    wchar_t expected[64];
    const wchar_t *p;
    size_t i = 0;
    wchar_t c;

    for (p = prefix; *p != L'\0'; ++p) {
        expected[i++] = *p;
    }
    if (index >= 10) {
        expected[i++] = (wchar_t)(L'0' + index / 10);
    }
    expected[i++] = (wchar_t)(L'0' + index % 10);
    expected[i] = L'\0';

    for (c = L'A'; c <= L'Z'; ++c) {
        wchar_t device[3];
        wchar_t target[1024];
        DWORD n;

        device[0] = c;
        device[1] = L':';
        device[2] = L'\0';

        n = QueryDosDeviceW(device,
                            target, (DWORD)(sizeof(target) / sizeof(target[0])));
        if (n == 0 || n >= sizeof(target) / sizeof(target[0])) {
            continue;
        }
        if (CompareStringOrdinal(target, -1, expected, -1, TRUE) == CSTR_EQUAL) {
            drive_letter[0] = (char)c;
            drive_letter[1] = ':';
            drive_letter[2] = '\0';
            return 1;
        }
    }

    return 0;
}

/*
 * Convert one path component to a Windows path.
 * Returns either `path` itself or `buf` containing the converted path.
 */
static const char *convert_path_component(const char *path, char *buf, size_t bufsize)
{
    int index;
    int len;

    if (!path || !*path || bufsize == 0) {
        return path;
    }

    /* Already a native Windows path: do not touch it. */
    if (is_windows_path(path)) {
        return path;
    }

    /*
     * Optical drives: /dev/srN, /dev/scdN -> "E:" (the drive letter
     * assigned to \Device\CdRomN).  If no drive letter is assigned,
     * fall back to "\\.\CdRomN".
     */
    if (parse_cdrom_device(path, &index)) {
        char drive[3];

        if (bufsize >= sizeof(drive) && find_cdrom_drive_letter(index, drive)) {
            memcpy(buf, drive, sizeof(drive));
            return buf;
        }
        len = snprintf(buf, bufsize, "\\\\.\\CdRom%d", index);
        if (len > 0 && (size_t)len < bufsize) {
            return buf;
        }
        return path;
    }

    /*
     * Other POSIX paths (for example /cygdrive/e/..., /home/...,
     * ./foo or a relative path) are converted with Cygwin's own
     * path conversion routine.  Strings containing ':' (disc:,
     * unknown Windows-style locators, ...) are left alone.
     */
    if (strchr(path, ':') == NULL) {
        if (cygwin_conv_path(CCP_POSIX_TO_WIN_A | CCP_ABSOLUTE,
                             path, buf, bufsize) == 0) {
            return buf;
        }
    }

    return path;
}

/*
 * Convert a MakeMKV locator such as
 *   /dev/sr0
 *   iso:/cygdrive/e/disc.iso
 *   file:/cygdrive/e/BDMV
 *   dev:/dev/sr0
 *   disc:9999
 * Prefixes (iso:, file:, dev:) are preserved.
 */
static const char *convert_locator(const char *locator, char *buf, size_t bufsize)
{
    static const struct {
        const char *prefix;
        size_t len;
    } prefixes[] = {
        { "iso:",  4 },
        { "file:", 5 },
        { "dev:",  4 },
    };
    size_t i;

    if (!locator || !*locator || bufsize == 0) {
        return locator;
    }

    for (i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); ++i) {
        size_t plen = prefixes[i].len;

        if (strncmp(locator, prefixes[i].prefix, plen) == 0) {
            const char *rest = locator + plen;
            const char *conv;
            size_t rlen;

            if (plen >= bufsize) {
                return locator;
            }
            conv = convert_path_component(rest, buf + plen, bufsize - plen);
            if (conv == buf + plen) {
                memcpy(buf, prefixes[i].prefix, plen);
                return buf;
            }
            /* Not converted: copy prefix + original rest. */
            rlen = strlen(rest);
            if (plen + rlen + 1 > bufsize) {
                return locator;
            }
            memcpy(buf, prefixes[i].prefix, plen);
            memcpy(buf + plen, rest, rlen + 1);
            return buf;
        }
    }

    return convert_path_component(locator, buf, bufsize);
}

/* ------------------------------------------------------------------ */
/* Loading the real native libmmbd64.dll                              */
/* ------------------------------------------------------------------ */

static HMODULE g_real_module;
static real_api_t g_real_api;
static pthread_once_t g_real_once = PTHREAD_ONCE_INIT;

static int append_wide(wchar_t *dst, size_t cap, const wchar_t *suffix)
{
    size_t n = 0;
    size_t i = 0;

    while (n < cap && dst[n] != L'\0') {
        ++n;
    }
    if (n >= cap) {
        return 0;
    }
    if (n > 0 && dst[n - 1] != L'\\' && dst[n - 1] != L'/') {
        if (n + 1 >= cap) {
            return 0;
        }
        dst[n++] = L'\\';
        dst[n] = L'\0';
    }
    while (suffix[i] != L'\0') {
        if (n + 1 >= cap) {
            return 0;
        }
        dst[n++] = suffix[i++];
    }
    dst[n] = L'\0';
    return 1;
}

static int get_wide_env(const wchar_t *name, wchar_t *out, size_t cap)
{
    DWORD n;

    if (cap == 0) {
        return 0;
    }
    n = GetEnvironmentVariableW(name, out, (DWORD)cap);
    return n > 0 && (size_t)n < cap;
}

static int env_path_to_wide(const char *value, wchar_t *out, size_t cap)
{
    int n;

    if (!value || !*value || cap == 0) {
        return 0;
    }
    if (value[0] == '/' || value[0] == '.') {
        return cygwin_conv_path(CCP_POSIX_TO_WIN_W | CCP_ABSOLUTE,
                                value, out, cap * sizeof(wchar_t)) == 0;
    }
    n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value, -1, out, (int)cap);
    if (n > 0) {
        return 1;
    }
    n = MultiByteToWideChar(CP_ACP, 0, value, -1, out, (int)cap);
    return n > 0;
}

static int win_env_exists(const wchar_t *name)
{
    wchar_t tmp[8];
    DWORD n = GetEnvironmentVariableW(name, tmp, (DWORD)(sizeof(tmp) / sizeof(tmp[0])));

    return n > 0 && n < sizeof(tmp) / sizeof(tmp[0]);
}

static int ascii_name_to_wide(const char *name, wchar_t *out, size_t cap)
{
    size_t i;

    for (i = 0; name[i] != '\0'; ++i) {
        if (i + 1 >= cap) {
            return 0;
        }
        out[i] = (wchar_t)(unsigned char)name[i];
    }
    out[i] = L'\0';
    return 1;
}

static int cygwin_env_value_to_wide(const char *value, wchar_t *out, size_t cap)
{
    int n;

    if (!value || !*value || cap == 0) {
        return 0;
    }
    if (value[0] == '/') {
        return cygwin_conv_path(CCP_POSIX_TO_WIN_W | CCP_ABSOLUTE,
                                value, out, cap * sizeof(wchar_t)) == 0;
    }
    n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value, -1, out, (int)cap);
    if (n > 0) {
        return 1;
    }
    n = MultiByteToWideChar(CP_ACP, 0, value, -1, out, (int)cap);
    return n > 0;
}

/*
 * Copy one variable from Cygwin's POSIX environment into the Win32
 * environment block, but only if it is not already there.
 */
static void copy_cygwin_env_to_win32(const char *name)
{
    const char *value = getenv(name);
    wchar_t wname[64];
    wchar_t wvalue[4096];

    if (!value || !*value) {
        return;
    }
    if (!ascii_name_to_wide(name, wname, sizeof(wname) / sizeof(wname[0]))) {
        return;
    }
    if (win_env_exists(wname)) {
        return;
    }
    if (cygwin_env_value_to_wide(value, wvalue, sizeof(wvalue) / sizeof(wvalue[0]))) {
        if (SetEnvironmentVariableW(wname, wvalue)) {
            debug_log("set native environment variable %s", name);
        }
    }
}

/*
 * A process started from a Cygwin shell has a Win32 environment block
 * that lacks several standard Windows variables (TEMP, TMP, USERPROFILE,
 * APPDATA, ComSpec, ...): Cygwin keeps them only in its POSIX environment.
 * When the native libmmbd64.dll launches makemkvcon64.exe with
 * CreateProcessW(), the child inherits that incomplete block and its
 * startup handshake times out (aacs_init() returns NULL, and
 * aacs_open_device(NULL, ...) then returns -6).
 *
 * Reconstruct the missing Win32 variables from Cygwin's values before
 * calling into libmmbd64.dll.  Variables that already exist in the Win32
 * environment are never overwritten.
 */
static void fix_native_environment(void)
{
    static const char * const names[] = {
        "ALLUSERSPROFILE",
        "APPDATA",
        "COMMONPROGRAMFILES",
        "COMSPEC",
        "HOMEDRIVE",
        "HOMEPATH",
        "LOCALAPPDATA",
        "MMBD_TRACE",
        "OS",
        "PATHEXT",
        "PROGRAMDATA",
        "PROGRAMFILES",
        "PUBLIC",
        "SYSTEMDRIVE",
        "SYSTEMROOT",
        "USERDOMAIN",
        "USERNAME",
        "USERPROFILE",
        "WINDIR",
    };
    wchar_t temp[4096];
    size_t i;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        copy_cygwin_env_to_win32(names[i]);
    }

    /* TEMP / TMP: Cygwin's values are usually "/tmp", not a Windows path. */
    if (!win_env_exists(L"TEMP") || !win_env_exists(L"TMP")) {
        const char *local = getenv("LOCALAPPDATA");
        int ok = 0;

        if (local && *local) {
            char temp_path[4096];
            size_t len = strlen(local);

            if (len + 6 < sizeof(temp_path)) {
                memcpy(temp_path, local, len);
                memcpy(temp_path + len, "\\Temp", 6); /* includes NUL */
                ok = cygwin_env_value_to_wide(temp_path, temp,
                                              sizeof(temp) / sizeof(temp[0]));
            }
        }
        if (!ok) {
            ok = cygwin_conv_path(CCP_POSIX_TO_WIN_W | CCP_ABSOLUTE, "/tmp",
                                  temp, sizeof(temp)) == 0;
        }
        if (ok) {
            if (!win_env_exists(L"TEMP")) {
                SetEnvironmentVariableW(L"TEMP", temp);
                debug_log("set native environment variable TEMP");
            }
            if (!win_env_exists(L"TMP")) {
                SetEnvironmentVariableW(L"TMP", temp);
                debug_log("set native environment variable TMP");
            }
        }
    }

    /* Parenthesized names do not exist in Cygwin's POSIX environment. */
    if (!win_env_exists(L"ProgramFiles(x86)")) {
        SetEnvironmentVariableW(L"ProgramFiles(x86)", L"C:\\Program Files (x86)");
        debug_log("set native environment variable ProgramFiles(x86)");
    }
    if (!win_env_exists(L"CommonProgramFiles(x86)")) {
        SetEnvironmentVariableW(L"CommonProgramFiles(x86)",
                                L"C:\\Program Files (x86)\\Common Files");
    }
}

static int get_self_dir(wchar_t *dir, size_t cap)
{
    typedef int (*self_fn_t)(wchar_t *, size_t);
    self_fn_t fn = get_self_dir;
    HMODULE hm = NULL;
    DWORD n;
    size_t i;

    if (cap == 0) {
        return 0;
    }
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)(uintptr_t)fn, &hm)) {
        return 0;
    }
    n = GetModuleFileNameW(hm, dir, (DWORD)cap);
    if (n == 0 || (size_t)n >= cap) {
        return 0;
    }
    i = (size_t)n;
    while (i > 0) {
        --i;
        if (dir[i] == L'\\' || dir[i] == L'/') {
            dir[i + 1] = L'\0';
            return 1;
        }
    }
    return 0;
}

static HMODULE load_real_module(void)
{
    HMODULE h;
    wchar_t path[32768];
    const char *override_path = getenv("CYGMMBD_LIBMMBD_PATH");

    /* Highest priority: explicit override. */
    if (override_path && *override_path) {
        if (env_path_to_wide(override_path, path, sizeof(path) / sizeof(path[0]))) {
            h = LoadLibraryW(path);
            if (h) {
                debug_log("loaded real libmmbd64.dll from CYGMMBD_LIBMMBD_PATH");
                return h;
            }
            fprintf(stderr, "cygmmbd: LoadLibraryW failed for "
                    "CYGMMBD_LIBMMBD_PATH (Windows error %lu)\n",
                    (unsigned long)GetLastError());
            fflush(stderr);
        } else {
            fprintf(stderr, "cygmmbd: could not convert CYGMMBD_LIBMMBD_PATH "
                    "to a Windows path\n");
            fflush(stderr);
        }
    }

    /* Next to cygmmbd.dll itself (typically /usr/bin). */
    if (get_self_dir(path, sizeof(path) / sizeof(path[0])) &&
        append_wide(path, sizeof(path) / sizeof(path[0]), L"libmmbd64.dll")) {
        h = LoadLibraryW(path);
        if (h) {
            debug_log("loaded real libmmbd64.dll next to cygmmbd.dll");
            return h;
        }
        debug_log("LoadLibraryW(next to cygmmbd.dll) failed: %lu",
                  (unsigned long)GetLastError());
    }

    /* Normal Windows DLL search order (application dir, PATH, ...). */
    h = LoadLibraryW(L"libmmbd64.dll");
    if (h) {
        debug_log("loaded real libmmbd64.dll via Windows DLL search path");
        return h;
    }
    debug_log("LoadLibraryW(libmmbd64.dll) failed: %lu",
              (unsigned long)GetLastError());

    /*
     * Standard MakeMKV installation directories.  The ProgramFiles
     * environment variables are tried first, but Cygwin's shell can drop
     * variable names containing parentheses, so use the usual literal
     * locations as fallbacks too.
     */
    if (get_wide_env(L"ProgramFiles(x86)", path, sizeof(path) / sizeof(path[0])) &&
        append_wide(path, sizeof(path) / sizeof(path[0]), L"MakeMKV\\libmmbd64.dll")) {
        h = LoadLibraryW(path);
        if (h) {
            debug_log("loaded real libmmbd64.dll from ProgramFiles(x86)");
            return h;
        }
    }
    h = LoadLibraryW(L"C:\\Program Files (x86)\\MakeMKV\\libmmbd64.dll");
    if (h) {
        debug_log("loaded real libmmbd64.dll from C:\\Program Files (x86)\\MakeMKV");
        return h;
    }
    if (get_wide_env(L"ProgramFiles", path, sizeof(path) / sizeof(path[0])) &&
        append_wide(path, sizeof(path) / sizeof(path[0]), L"MakeMKV\\libmmbd64.dll")) {
        h = LoadLibraryW(path);
        if (h) {
            debug_log("loaded real libmmbd64.dll from ProgramFiles");
            return h;
        }
    }
    h = LoadLibraryW(L"C:\\Program Files\\MakeMKV\\libmmbd64.dll");
    if (h) {
        debug_log("loaded real libmmbd64.dll from C:\\Program Files\\MakeMKV");
        return h;
    }

    return NULL;
}

static void init_real_api(void)
{
    HMODULE h;
    int missing = 0;

    fix_native_environment();
    h = load_real_module();

    if (!h) {
        fprintf(stderr, "cygmmbd: failed to load the real libmmbd64.dll; "
                "set CYGMMBD_LIBMMBD_PATH to its full path\n");
        fflush(stderr);
        return;
    }
    g_real_module = h;

#define RESOLVE(name) do {                                              \
        FARPROC proc_ = GetProcAddress(g_real_module, #name);           \
        memcpy(&g_real_api.name, &proc_, sizeof(proc_));                \
        if (!proc_) {                                                   \
            ++missing;                                                  \
        }                                                               \
    } while (0)

    RESOLVE(mmbd_get_version_string);
    RESOLVE(mmbd_create_context);
    RESOLVE(mmbd_destroy_context);
    RESOLVE(mmbd_open);
    RESOLVE(mmbd_close);
    RESOLVE(mmbd_get_mkb_version);
    RESOLVE(mmbd_get_disc_id);
    RESOLVE(mmbd_decrypt_unit);
    RESOLVE(mmbd_get_busenc);

    RESOLVE(aacs_get_version);
    RESOLVE(aacs_init);
    RESOLVE(aacs_open);
    RESOLVE(aacs_open2);
    RESOLVE(aacs_open_device);
    RESOLVE(aacs_close);
    RESOLVE(aacs_select_title);
    RESOLVE(aacs_decrypt_unit);
    RESOLVE(aacs_decrypt_bus);
    RESOLVE(aacs_get_mkb_version);
    RESOLVE(aacs_get_disc_id);
    RESOLVE(aacs_get_vid);
    RESOLVE(aacs_get_pmsn);
    RESOLVE(aacs_get_mk);
    RESOLVE(aacs_get_content_cert_id);
    RESOLVE(aacs_get_bdj_root_cert_hash);
    RESOLVE(aacs_set_fopen);
    RESOLVE(aacs_register_file);
    RESOLVE(aacs_get_hrl);
    RESOLVE(aacs_get_drl);
    RESOLVE(aacs_free_rl);
    RESOLVE(aacs_get_device_binding_id);
    RESOLVE(aacs_get_device_nonce);
    RESOLVE(aacs_get_bus_encryption);
    RESOLVE(aacs_get_basic_cci);

    RESOLVE(bdplus_init);
    RESOLVE(bdplus_free);
    RESOLVE(bdplus_set_title);
    RESOLVE(bdplus_seek);
    RESOLVE(bdplus_fixup);
    RESOLVE(bdplus_mmap);
    RESOLVE(bdplus_psr);
    RESOLVE(bdplus_event);
    RESOLVE(bdplus_start);
    RESOLVE(bdplus_m2ts);
    RESOLVE(bdplus_m2ts_close);
    RESOLVE(bdplus_set_mk);
    RESOLVE(bdplus_get_code_gen);
    RESOLVE(bdplus_get_code_date);
    RESOLVE(bdplus_set_fopen);

#undef RESOLVE

    if (missing) {
        debug_log("%d function(s) are missing in the real libmmbd64.dll", missing);
    } else {
        debug_log("loaded real libmmbd64.dll (49 functions)");
    }
}

static const real_api_t *get_api(void)
{
    pthread_once(&g_real_once, init_real_api);
    return g_real_module ? &g_real_api : NULL;
}

/* ------------------------------------------------------------------ */
/* Exported functions                                                 */
/* ------------------------------------------------------------------ */

/* ---------------------------- mmbd API ---------------------------- */

CYGMMBD_API const char * __cdecl mmbd_get_version_string(void)
{
    const real_api_t *api = get_api();

    if (api && api->mmbd_get_version_string) {
        return api->mmbd_get_version_string();
    }
    return "cygmmbd (libmmbd64.dll not loaded)";
}

CYGMMBD_API MMBD * __cdecl mmbd_create_context(void *user_context,
                                               mmbd_output_proc_t output_proc,
                                               const char *argp[])
{
    const real_api_t *api = get_api();

    if (!api || !api->mmbd_create_context) {
        return NULL;
    }
    return api->mmbd_create_context(user_context, output_proc, argp);
}

CYGMMBD_API void __cdecl mmbd_destroy_context(MMBD *mmbd)
{
    const real_api_t *api = get_api();

    if (api && api->mmbd_destroy_context) {
        api->mmbd_destroy_context(mmbd);
    }
}

CYGMMBD_API int __cdecl mmbd_open(MMBD *mmbd, const char *locator)
{
    const real_api_t *api = get_api();
    char locbuf[CYGMMBD_PATH_BUF];
    const char *loc;

    if (!api || !api->mmbd_open) {
        return -1;
    }
    loc = convert_locator(locator, locbuf, sizeof(locbuf));
    debug_path("mmbd_open", locator, loc);
    return api->mmbd_open(mmbd, loc);
}

CYGMMBD_API int __cdecl mmbd_close(MMBD *mmbd)
{
    const real_api_t *api = get_api();

    if (!api || !api->mmbd_close) {
        return -1;
    }
    return api->mmbd_close(mmbd);
}

CYGMMBD_API unsigned int __cdecl mmbd_get_mkb_version(MMBD *mmbd)
{
    const real_api_t *api = get_api();

    if (!api || !api->mmbd_get_mkb_version) {
        return 0;
    }
    return api->mmbd_get_mkb_version(mmbd);
}

CYGMMBD_API const uint8_t * __cdecl mmbd_get_disc_id(MMBD *mmbd)
{
    const real_api_t *api = get_api();

    if (!api || !api->mmbd_get_disc_id) {
        return NULL;
    }
    return api->mmbd_get_disc_id(mmbd);
}

CYGMMBD_API int __cdecl mmbd_decrypt_unit(MMBD *mmbd, uint32_t name_flags,
                                           uint64_t file_offset, uint8_t *buf)
{
    const real_api_t *api = get_api();

    if (!api || !api->mmbd_decrypt_unit) {
        return -1;
    }
    return api->mmbd_decrypt_unit(mmbd, name_flags, file_offset, buf);
}

CYGMMBD_API int __cdecl mmbd_get_busenc(MMBD *mmbd)
{
    const real_api_t *api = get_api();

    if (!api || !api->mmbd_get_busenc) {
        return 0;
    }
    return api->mmbd_get_busenc(mmbd);
}

/* ------------------------ libaacs-like API ------------------------ */

CYGMMBD_API void __cdecl aacs_get_version(int *major, int *minor, int *micro)
{
    const real_api_t *api = get_api();

    if (api && api->aacs_get_version) {
        api->aacs_get_version(major, minor, micro);
        return;
    }
    if (major) {
        *major = 0;
    }
    if (minor) {
        *minor = 0;
    }
    if (micro) {
        *micro = 0;
    }
}

CYGMMBD_API AACS * __cdecl aacs_init(void)
{
    const real_api_t *api = get_api();

    if (!api || !api->aacs_init) {
        return NULL;
    }
    return api->aacs_init();
}

CYGMMBD_API AACS * __cdecl aacs_open(const char *path, const char *keyfile_path)
{
    const real_api_t *api = get_api();
    char pathbuf[CYGMMBD_PATH_BUF];
    char keybuf[CYGMMBD_PATH_BUF];
    const char *real_path;
    const char *real_keyfile;

    if (!api || !api->aacs_open) {
        return NULL;
    }
    real_path = convert_path_component(path, pathbuf, sizeof(pathbuf));
    real_keyfile = convert_path_component(keyfile_path, keybuf, sizeof(keybuf));
    debug_path("aacs_open(path)", path, real_path);
    debug_path("aacs_open(keyfile)", keyfile_path, real_keyfile);
    return api->aacs_open(real_path, real_keyfile);
}

CYGMMBD_API AACS * __cdecl aacs_open2(const char *path, const char *keyfile_path,
                                       int *error_code)
{
    const real_api_t *api = get_api();
    char pathbuf[CYGMMBD_PATH_BUF];
    char keybuf[CYGMMBD_PATH_BUF];
    const char *real_path;
    const char *real_keyfile;

    if (!api || !api->aacs_open2) {
        if (error_code) {
            *error_code = -1;
        }
        return NULL;
    }
    real_path = convert_path_component(path, pathbuf, sizeof(pathbuf));
    real_keyfile = convert_path_component(keyfile_path, keybuf, sizeof(keybuf));
    debug_path("aacs_open2(path)", path, real_path);
    debug_path("aacs_open2(keyfile)", keyfile_path, real_keyfile);
    return api->aacs_open2(real_path, real_keyfile, error_code);
}

CYGMMBD_API int __cdecl aacs_open_device(AACS *aacs, const char *path,
                                         const char *keyfile_path)
{
    const real_api_t *api = get_api();
    char pathbuf[CYGMMBD_PATH_BUF];
    char keybuf[CYGMMBD_PATH_BUF];
    const char *real_path;
    const char *real_keyfile;

    if (!api || !api->aacs_open_device) {
        return -1;
    }
    real_path = convert_path_component(path, pathbuf, sizeof(pathbuf));
    real_keyfile = convert_path_component(keyfile_path, keybuf, sizeof(keybuf));
    debug_path("aacs_open_device(path)", path, real_path);
    debug_path("aacs_open_device(keyfile)", keyfile_path, real_keyfile);
    return api->aacs_open_device(aacs, real_path, real_keyfile);
}

CYGMMBD_API void __cdecl aacs_close(AACS *aacs)
{
    const real_api_t *api = get_api();

    if (api && api->aacs_close) {
        api->aacs_close(aacs);
    }
}

CYGMMBD_API void __cdecl aacs_select_title(AACS *aacs, uint32_t title)
{
    const real_api_t *api = get_api();

    if (api && api->aacs_select_title) {
        api->aacs_select_title(aacs, title);
    }
}

CYGMMBD_API int __cdecl aacs_decrypt_unit(AACS *aacs, uint8_t *buf)
{
    const real_api_t *api = get_api();

    if (!api || !api->aacs_decrypt_unit) {
        return 0;
    }
    return api->aacs_decrypt_unit(aacs, buf);
}

CYGMMBD_API int __cdecl aacs_decrypt_bus(AACS *aacs, uint8_t *buf)
{
    const real_api_t *api = get_api();

    if (!api || !api->aacs_decrypt_bus) {
        return 0;
    }
    return api->aacs_decrypt_bus(aacs, buf);
}

CYGMMBD_API int __cdecl aacs_get_mkb_version(AACS *aacs)
{
    const real_api_t *api = get_api();

    if (!api || !api->aacs_get_mkb_version) {
        return 0;
    }
    return api->aacs_get_mkb_version(aacs);
}

CYGMMBD_API const uint8_t * __cdecl aacs_get_disc_id(AACS *aacs)
{
    const real_api_t *api = get_api();

    if (!api || !api->aacs_get_disc_id) {
        return NULL;
    }
    return api->aacs_get_disc_id(aacs);
}

CYGMMBD_API const uint8_t * __cdecl aacs_get_vid(AACS *aacs)
{
    const real_api_t *api = get_api();

    if (!api || !api->aacs_get_vid) {
        return NULL;
    }
    return api->aacs_get_vid(aacs);
}

CYGMMBD_API const uint8_t * __cdecl aacs_get_pmsn(AACS *aacs)
{
    const real_api_t *api = get_api();

    if (!api || !api->aacs_get_pmsn) {
        return NULL;
    }
    return api->aacs_get_pmsn(aacs);
}

CYGMMBD_API const uint8_t * __cdecl aacs_get_mk(AACS *aacs)
{
    const real_api_t *api = get_api();

    if (!api || !api->aacs_get_mk) {
        return NULL;
    }
    return api->aacs_get_mk(aacs);
}

CYGMMBD_API const uint8_t * __cdecl aacs_get_content_cert_id(AACS *aacs)
{
    const real_api_t *api = get_api();

    if (!api || !api->aacs_get_content_cert_id) {
        return NULL;
    }
    return api->aacs_get_content_cert_id(aacs);
}

CYGMMBD_API const uint8_t * __cdecl aacs_get_bdj_root_cert_hash(AACS *aacs)
{
    const real_api_t *api = get_api();

    if (!api || !api->aacs_get_bdj_root_cert_hash) {
        return NULL;
    }
    return api->aacs_get_bdj_root_cert_hash(aacs);
}

CYGMMBD_API void __cdecl aacs_set_fopen(AACS *aacs, void *handle, void *p)
{
    const real_api_t *api = get_api();

    if (api && api->aacs_set_fopen) {
        api->aacs_set_fopen(aacs, handle, p);
    }
}

CYGMMBD_API void * __cdecl aacs_register_file(void *p)
{
    const real_api_t *api = get_api();

    if (!api || !api->aacs_register_file) {
        return NULL;
    }
    return api->aacs_register_file(p);
}

CYGMMBD_API AACS_RL_ENTRY * __cdecl aacs_get_hrl(int *num_entries, int *mkb_version)
{
    const real_api_t *api = get_api();

    if (!api || !api->aacs_get_hrl) {
        if (num_entries) {
            *num_entries = 0;
        }
        if (mkb_version) {
            *mkb_version = 0;
        }
        return NULL;
    }
    return api->aacs_get_hrl(num_entries, mkb_version);
}

CYGMMBD_API AACS_RL_ENTRY * __cdecl aacs_get_drl(int *num_entries, int *mkb_version)
{
    const real_api_t *api = get_api();

    if (!api || !api->aacs_get_drl) {
        if (num_entries) {
            *num_entries = 0;
        }
        if (mkb_version) {
            *mkb_version = 0;
        }
        return NULL;
    }
    return api->aacs_get_drl(num_entries, mkb_version);
}

CYGMMBD_API void __cdecl aacs_free_rl(AACS_RL_ENTRY **rl)
{
    const real_api_t *api = get_api();

    if (api && api->aacs_free_rl) {
        api->aacs_free_rl(rl);
    }
}

CYGMMBD_API const uint8_t * __cdecl aacs_get_device_binding_id(AACS *aacs)
{
    const real_api_t *api = get_api();

    if (!api || !api->aacs_get_device_binding_id) {
        return NULL;
    }
    return api->aacs_get_device_binding_id(aacs);
}

CYGMMBD_API const uint8_t * __cdecl aacs_get_device_nonce(AACS *aacs)
{
    const real_api_t *api = get_api();

    if (!api || !api->aacs_get_device_nonce) {
        return NULL;
    }
    return api->aacs_get_device_nonce(aacs);
}

CYGMMBD_API uint32_t __cdecl aacs_get_bus_encryption(AACS *aacs)
{
    const real_api_t *api = get_api();

    if (!api || !api->aacs_get_bus_encryption) {
        return 0;
    }
    return api->aacs_get_bus_encryption(aacs);
}

CYGMMBD_API struct aacs_basic_cci * __cdecl aacs_get_basic_cci(AACS *aacs,
                                                               uint32_t title)
{
    const real_api_t *api = get_api();

    if (!api || !api->aacs_get_basic_cci) {
        return NULL;
    }
    return api->aacs_get_basic_cci(aacs, title);
}

/* ----------------------- libbdplus-like API ----------------------- */

CYGMMBD_API BDPLUS_CTX * __cdecl bdplus_init(const char *path,
                                             const char *keyfile_path,
                                             const uint8_t *aacs_vid)
{
    const real_api_t *api = get_api();
    char pathbuf[CYGMMBD_PATH_BUF];
    char keybuf[CYGMMBD_PATH_BUF];
    const char *real_path;
    const char *real_keyfile;

    if (!api || !api->bdplus_init) {
        return NULL;
    }
    real_path = convert_path_component(path, pathbuf, sizeof(pathbuf));
    real_keyfile = convert_path_component(keyfile_path, keybuf, sizeof(keybuf));
    debug_path("bdplus_init(path)", path, real_path);
    debug_path("bdplus_init(keyfile)", keyfile_path, real_keyfile);
    return api->bdplus_init(real_path, real_keyfile, aacs_vid);
}

CYGMMBD_API int __cdecl bdplus_free(BDPLUS_CTX *ctx)
{
    const real_api_t *api = get_api();

    if (!api || !api->bdplus_free) {
        return -1;
    }
    return api->bdplus_free(ctx);
}

CYGMMBD_API int __cdecl bdplus_set_title(BDPLUS_CTX *ctx, uint32_t clip_id)
{
    const real_api_t *api = get_api();

    if (!api || !api->bdplus_set_title) {
        return -1;
    }
    return api->bdplus_set_title(ctx, clip_id);
}

CYGMMBD_API int __cdecl bdplus_seek(BDPLUS_CTX *ctx, uint64_t offset)
{
    const real_api_t *api = get_api();

    if (!api || !api->bdplus_seek) {
        return -1;
    }
    return api->bdplus_seek(ctx, offset);
}

CYGMMBD_API int __cdecl bdplus_fixup(BDPLUS_CTX *ctx, size_t len, uint8_t *buffer)
{
    const real_api_t *api = get_api();

    if (!api || !api->bdplus_fixup) {
        return -1;
    }
    return api->bdplus_fixup(ctx, len, buffer);
}

CYGMMBD_API int __cdecl bdplus_mmap(BDPLUS_CTX *ctx, uint32_t region_id, void *mem)
{
    const real_api_t *api = get_api();

    if (!api || !api->bdplus_mmap) {
        return -1;
    }
    return api->bdplus_mmap(ctx, region_id, mem);
}

CYGMMBD_API int __cdecl bdplus_psr(BDPLUS_CTX *ctx, void *regs, void *read, void *write)
{
    const real_api_t *api = get_api();

    if (!api || !api->bdplus_psr) {
        return -1;
    }
    return api->bdplus_psr(ctx, regs, read, write);
}

CYGMMBD_API int __cdecl bdplus_event(BDPLUS_CTX *ctx, uint32_t event,
                                     uint32_t param1, uint32_t param2)
{
    const real_api_t *api = get_api();

    if (!api || !api->bdplus_event) {
        return -1;
    }
    return api->bdplus_event(ctx, event, param1, param2);
}

CYGMMBD_API int __cdecl bdplus_start(BDPLUS_CTX *ctx)
{
    const real_api_t *api = get_api();

    if (!api || !api->bdplus_start) {
        return -1;
    }
    return api->bdplus_start(ctx);
}

CYGMMBD_API BDPLUS_ST * __cdecl bdplus_m2ts(BDPLUS_CTX *ctx, uint32_t clip_id)
{
    const real_api_t *api = get_api();

    if (!api || !api->bdplus_m2ts) {
        return NULL;
    }
    return api->bdplus_m2ts(ctx, clip_id);
}

CYGMMBD_API int __cdecl bdplus_m2ts_close(BDPLUS_ST *st)
{
    const real_api_t *api = get_api();

    if (!api || !api->bdplus_m2ts_close) {
        return -1;
    }
    return api->bdplus_m2ts_close(st);
}

CYGMMBD_API int __cdecl bdplus_set_mk(BDPLUS_CTX *ctx, const uint8_t *aacs_mk)
{
    const real_api_t *api = get_api();

    if (!api || !api->bdplus_set_mk) {
        return -1;
    }
    return api->bdplus_set_mk(ctx, aacs_mk);
}

CYGMMBD_API int __cdecl bdplus_get_code_gen(BDPLUS_CTX *ctx)
{
    const real_api_t *api = get_api();

    if (!api || !api->bdplus_get_code_gen) {
        return -1;
    }
    return api->bdplus_get_code_gen(ctx);
}

CYGMMBD_API int __cdecl bdplus_get_code_date(BDPLUS_CTX *ctx)
{
    const real_api_t *api = get_api();

    if (!api || !api->bdplus_get_code_date) {
        return -1;
    }
    return api->bdplus_get_code_date(ctx);
}

CYGMMBD_API void __cdecl bdplus_set_fopen(BDPLUS_CTX *ctx, void *handle, void *p)
{
    const real_api_t *api = get_api();

    if (api && api->bdplus_set_fopen) {
        api->bdplus_set_fopen(ctx, handle, p);
    }
}
