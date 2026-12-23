#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <limits.h>
#ifdef _WIN32
#include <windows.h>
#define HS_FIND GetProcAddress
#define HS_CLOSE FreeLibrary
#else
#include <dlfcn.h>
#define HS_FIND dlsym
#define HS_CLOSE dlclose
#endif

typedef struct VoskModel VoskModel;
typedef struct VoskRecognizer VoskRecognizer;
typedef struct HsModel {
    void *lib;
    VoskModel *model;
    unsigned refs;
    VoskModel *(*model_new)(const char *);
    void (*model_free)(VoskModel *);
    VoskRecognizer *(*recognizer_new)(VoskModel *, float);
    void (*recognizer_free)(VoskRecognizer *);
    int (*recognizer_accept_waveform)(VoskRecognizer *, const char *, int);
    const char *(*recognizer_partial_result)(VoskRecognizer *);
    const char *(*recognizer_result)(VoskRecognizer *);
    const char *(*recognizer_final_result)(VoskRecognizer *);
} HsModel;

typedef struct HsSession {
    HsModel *owner;
    VoskRecognizer *recognizer;
} HsSession;

static void hs_release(HsModel *m) {
    if (--m->refs) return;
    if (m->model) m->model_free(m->model);
    if (m->lib) HS_CLOSE(m->lib);
    free(m);
}

static HsModel *hs_load(const char *path, const char *library) {
    HsModel *m = calloc(1, sizeof(*m));
    if (!m) return NULL;
    m->refs = 1;
#ifdef _WIN32
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, library, -1, NULL, 0);
    wchar_t *wide = n ? calloc(n, sizeof(wchar_t)) : NULL;
    if (wide && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, library, -1, wide, n))
        m->lib = LoadLibraryExW(wide, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    free(wide);
#else
    m->lib = dlopen(*library ? library : NULL, RTLD_NOW | RTLD_LOCAL);
#endif
    if (!m->lib) goto fail;
#define HS_BIND(name) if (!(m->name = (void *)HS_FIND(m->lib, "vosk_" #name))) goto fail
    HS_BIND(model_new);
    HS_BIND(model_free);
    HS_BIND(recognizer_new);
    HS_BIND(recognizer_free);
    HS_BIND(recognizer_accept_waveform);
    HS_BIND(recognizer_partial_result);
    HS_BIND(recognizer_result);
    HS_BIND(recognizer_final_result);
#undef HS_BIND
    m->model = m->model_new(path);
    if (m->model) return m;
fail:
    hs_release(m);
    return NULL;
}

static HsSession *hs_start(HsModel *m, int64_t rate) {
    HsSession *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->recognizer = m->recognizer_new(m->model, (float)rate);
    if (!s->recognizer) {
        free(s);
        return NULL;
    }
    s->owner = m;
    ++m->refs;
    return s;
}

static void hs_cancel(HsSession *s) {
    if (!s->owner) return;
    s->owner->recognizer_free(s->recognizer);
    hs_release(s->owner);
    s->owner = NULL;
}

static void hs_drop(HsSession *s) {
    hs_cancel(s);
    free(s);
}

static int32_t hs_accept(HsSession *s, const uint8_t *bytes, size_t count) {
    if (!s->owner || !count || count > INT_MAX || count % 2) return -1;
    return s->owner->recognizer_accept_waveform(s->recognizer, (const char *)bytes, (int)count);
}

static const char *hs_result(HsSession *s, int32_t kind) {
    if (!s->owner) return "";
    const char *json = kind == 0 ? s->owner->recognizer_partial_result(s->recognizer)
                     : kind == 1 ? s->owner->recognizer_result(s->recognizer)
                                 : s->owner->recognizer_final_result(s->recognizer);
    return json ? json : "";
}
