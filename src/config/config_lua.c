#include "config/config_lua.h"

#include <errno.h>
#include <stdio.h>
#include <unistd.h>

#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>

#include "flatten_lua.h"   /* dihasilkan dari flatten.lua: flatten_lua_source */
#include "util/log.h"

/* Isi lua_tostring() yang aman dari NULL (objek error yang bukan string). */
static const char *message_at(lua_State *L, int idx)
{
    const char *m = lua_tostring(L, idx);

    return m ? m : "(error object is not a string)";
}

/* Entri ke-idx di tabel hasil flatten: { path, nilai }. */
static void apply_entry(lua_State *L, int entry_idx, Config *cfg, const char *file, int *n_errors)
{
    char err[256] = "";
    int r = -EINVAL;

    lua_rawgeti(L, entry_idx, 1);   /* path  */
    lua_rawgeti(L, entry_idx, 2);   /* nilai */

    if (lua_type(L, -2) != LUA_TSTRING) {
        snprintf(err, sizeof(err), "malformed entry");
    } else if (lua_type(L, -1) == LUA_TNUMBER) {
        r = config_set_number(cfg, lua_tostring(L, -2), lua_tonumber(L, -1), err, sizeof(err));
    } else if (lua_type(L, -1) == LUA_TSTRING) {
        r = config_set_string(cfg, lua_tostring(L, -2), lua_tostring(L, -1), err, sizeof(err));
    } else {
        snprintf(err, sizeof(err), "%s: unsupported value", lua_tostring(L, -2));
    }

    if (r < 0) {
        log_error("%s: %s", file, err);
        (*n_errors)++;
    }
    lua_pop(L, 2);
}

/* Memanggil fn(i) untuk tiap elemen array di tabel `list_idx` sampai nil. */
static void each_element(lua_State *L, int list_idx, void (*fn)(lua_State *, int, void *), void *ud)
{
    for (int i = 1;; i++) {
        lua_rawgeti(L, list_idx, i);
        if (lua_isnil(L, -1)) {
            lua_pop(L, 1);
            return;
        }
        fn(L, lua_gettop(L), ud);
        lua_pop(L, 1);
    }
}

typedef struct {
    Config     *cfg;
    const char *file;
    int        *n_errors;
} ApplyCtx;

static void on_entry(lua_State *L, int idx, void *ud)
{
    ApplyCtx *c = ud;

    apply_entry(L, idx, c->cfg, c->file, c->n_errors);
}

static void on_error(lua_State *L, int idx, void *ud)
{
    ApplyCtx *c = ud;

    log_error("%s: %s", c->file, message_at(L, idx));
    (*c->n_errors)++;
}

int config_load_lua(const char *path, Config *cfg, int *n_errors)
{
    *n_errors = 0;

    if (access(path, R_OK) != 0)
        return errno == ENOENT ? -ENOENT : -errno;

    lua_State *L = luaL_newstate();
    if (!L)
        return -ENOMEM;
    luaL_openlibs(L);

    int rc = -EINVAL;

    /* 1. Fungsi flatten ditaruh di dasar stack. */
    if (luaL_loadstring(L, flatten_lua_source) != 0 || lua_pcall(L, 0, 1, 0) != 0) {
        log_error("internal error loading the config helper: %s", message_at(L, -1));
        goto out;
    }

    /* 2. Jalankan config; hasilnya (tabel) ada di atas flatten. */
    if (luaL_loadfile(L, path) != 0 || lua_pcall(L, 0, 1, 0) != 0) {
        log_error("%s", message_at(L, -1));
        goto out;
    }
    if (!lua_istable(L, -1)) {
        log_error("%s: the config must return a table (did you forget `return`?)", path);
        goto out;
    }

    /* 3. flatten(tabel) -> entries, errors */
    if (lua_pcall(L, 1, 2, 0) != 0) {
        log_error("%s: %s", path, message_at(L, -1));
        goto out;
    }

    const int errors_idx  = lua_gettop(L);
    const int entries_idx = errors_idx - 1;
    ApplyCtx ctx = { .cfg = cfg, .file = path, .n_errors = n_errors };

    each_element(L, errors_idx, on_error, &ctx);
    each_element(L, entries_idx, on_entry, &ctx);
    rc = 0;

out:
    lua_close(L);
    return rc;
}
