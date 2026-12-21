/*
 * openvilklen.conf format (limine-like):
 *
 *   # comment
 *   timeout: 5            (seconds, "no" = wait forever, 0 = boot immediately)
 *   default: 1            (1-based entry number)
 *   editor:  yes
 *   title:   My Computer
 *
 *   /Entry name
 *       protocol: linux           (or: efi, iso, bios)
 *       kernel:   boot():/vmlinuz (alias: path)
 *       initrd:   /initramfs.img  (can be repeated)
 *       cmdline:  root=/dev/sda2 rw quiet
 */
#include "config.h"

FileRef config_fileref(const char *v) {
    FileRef r = { 0, v };
    if (v[0] == 'b' && v[1] == 'o' && v[2] == 'o' && v[3] == 't' && v[4] == '(' && v[5] == ')' && v[6] == ':') {
        r.path = v + 7;
    } else if (v[0] == 'f' && v[1] == 's' && v[2] >= '0' && v[2] <= '9') {
        const char *p = v + 2; int n = 0;
        while (*p >= '0' && *p <= '9') n = n * 10 + (*p++ - '0');
        if (*p == ':') { r.vol = n; r.path = p + 1; }
    }
    return r;
}

static bool parse_bool(const char *v, bool def) {
    if (kstreq_ci(v, "yes") || kstreq_ci(v, "true") || kstreq_ci(v, "on") || kstreq_ci(v, "1")) return true;
    if (kstreq_ci(v, "no") || kstreq_ci(v, "false") || kstreq_ci(v, "off") || kstreq_ci(v, "0")) return false;
    return def;
}
static int parse_int(const char *v, int def) {
    if (*v < '0' || *v > '9') return def;
    int n = 0; while (*v >= '0' && *v <= '9') n = n * 10 + (*v++ - '0');
    return n;
}

static int parse_hex(const char *v) {
    int n = 0;
    for (;; v++) {
        if (*v >= '0' && *v <= '9') n = n * 16 + (*v - '0');
        else if (*v >= 'a' && *v <= 'f') n = n * 16 + (*v - 'a' + 10);
        else if (*v >= 'A' && *v <= 'F') n = n * 16 + (*v - 'A' + 10);
        else return n;
    }
}

int config_parse(char *text, Config *cfg) {
    int problems = 0;
    int def_num = 1;
    const char *def_name = NULL;
    Entry *cur = NULL;

    cfg->title = "OpenVilklen Boot Manager";
    cfg->timeout = 5;
    cfg->editor = true;
    cfg->def = 0;
    cfg->n = 0;

    char *p = text;
    while (*p) {
        char *line = p;
        while (*p && *p != '\n') p++;
        if (*p) *p++ = 0;
        line = ktrim(line);
        if (!*line || *line == '#') continue;

        if (*line == '/') {                       /* new entry */
            while (*line == '/') line++;
            if (cfg->n >= MAX_ENTRIES) { problems++; cur = NULL; continue; }
            cur = &cfg->entries[cfg->n++];
            memset(cur, 0, sizeof *cur);
            cur->name = *ktrim(line) ? ktrim(line) : "(unnamed)";
            cur->proto = PROTO_LINUX;
            continue;
        }

        char *colon = line;
        while (*colon && *colon != ':') colon++;
        if (!*colon) { problems++; continue; }
        *colon = 0;
        char *key = ktrim(line), *val = ktrim(colon + 1);

        if (!cur) {                               /* global options */
            if (kstreq_ci(key, "timeout")) cfg->timeout = (kstreq_ci(val, "no") || kstreq_ci(val, "never")) ? -1 : parse_int(val, 5);
            else if (kstreq_ci(key, "default")) { if (*val >= '0' && *val <= '9') def_num = parse_int(val, 1); else def_name = val; }
            else if (kstreq_ci(key, "editor")) cfg->editor = parse_bool(val, true);
            else if (kstreq_ci(key, "title")) cfg->title = val;
            else problems++;
            continue;
        }

        if (kstreq_ci(key, "protocol")) {
            if (kstreq_ci(val, "linux")) cur->proto = PROTO_LINUX;
            else if (kstreq_ci(val, "efi") || kstreq_ci(val, "chainload")) cur->proto = PROTO_EFI;
            else if (kstreq_ci(val, "iso")) cur->proto = PROTO_ISO;
            else if (kstreq_ci(val, "bios") || kstreq_ci(val, "chain")) cur->proto = PROTO_BIOS;
            else problems++;
        } else if (kstreq_ci(key, "kernel") || kstreq_ci(key, "path") || kstreq_ci(key, "kernel_path") || kstreq_ci(key, "image")) {
            cur->image = config_fileref(val);
        } else if (kstreq_ci(key, "initrd") || kstreq_ci(key, "module_path")) {
            if (cur->ninitrd < MAX_INITRD) cur->initrd[cur->ninitrd++] = config_fileref(val); else problems++;
        } else if (kstreq_ci(key, "iso") || kstreq_ci(key, "iso_path")) {
            cur->iso = config_fileref(val);
        } else if (kstreq_ci(key, "partition")) {
            cur->partition = parse_int(val, 0);
        } else if (kstreq_ci(key, "drive")) {
            cur->drive = (val[0] == '0' && (val[1] == 'x' || val[1] == 'X')) ? parse_hex(val + 2) : parse_int(val, 0);
        } else if (kstreq_ci(key, "cmdline") || kstreq_ci(key, "options")) {
            cur->cmdline = val;
        } else problems++;
    }

    /* drop entries that have no image */
    int w = 0;
    for (int i = 0; i < cfg->n; i++) {
        if ((!cfg->entries[i].image.path && cfg->entries[i].proto != PROTO_BIOS) ||
            (cfg->entries[i].proto == PROTO_ISO && !cfg->entries[i].iso.path)) { problems++; continue; }
        if (w != i) cfg->entries[w] = cfg->entries[i];
        w++;
    }
    cfg->n = w;

    cfg->def = def_num - 1;
    if (def_name) for (int i = 0; i < cfg->n; i++) if (kstreq_ci(cfg->entries[i].name, def_name)) cfg->def = i;
    if (cfg->def < 0 || cfg->def >= cfg->n) cfg->def = 0;
    return problems;
}

void config_drop(Config *cfg, Proto p) {
    int w = 0, newdef = 0;
    for (int i = 0; i < cfg->n; i++) {
        if (cfg->entries[i].proto == p) continue;
        if (i == cfg->def) newdef = w;
        if (w != i) cfg->entries[w] = cfg->entries[i];
        w++;
    }
    cfg->n = w;
    cfg->def = newdef;
}
