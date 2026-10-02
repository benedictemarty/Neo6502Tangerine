/* SPDX-License-Identifier: EUPL-1.2 */
#include "mt_menu.h"

#include <stdio.h>
#include <string.h>

/* Entrées de la page principale */
enum { IT_UNIT, IT_GAMES, IT_RESCAN, IT_RESET, IT_RESUME, IT_TAPE_PLAY, IT_TAPE_REC, IT_KEYBOARD, IT_GAME_FILES };

typedef struct { int kind, unit; } item;

static int main_items(const mt_menu *m, item *it)
{
    int n = 0;
    if (m->disks)
        for (int u = 0; u < TD_UNITS; u++) it[n++] = (item){ IT_UNIT, u };
    if (m->tape) {
        it[n++] = (item){ IT_TAPE_PLAY, 0 };
        it[n++] = (item){ IT_TAPE_REC, 0 };
    }
    if (m->ngames) it[n++] = (item){ IT_GAMES, 0 };
    it[n++] = (item){ IT_GAME_FILES, 0 };
    if (m->keyboard) it[n++] = (item){ IT_KEYBOARD, 0 };
    it[n++] = (item){ IT_RESCAN, 0 };
    it[n++] = (item){ IT_RESET, 0 };
    it[n++] = (item){ IT_RESUME, 0 };
    return n;
}

void mm_init(mt_menu *m)
{
    memset(m, 0, sizeof *m);
    m->title = "MICROTAN 65";
}

void mm_open(mt_menu *m)
{
    m->page = MM_PAGE_MAIN;
    item it[16];
    int n = main_items(m, it);
    if (m->cursor >= n) m->cursor = 0;
}

void mm_message(mt_menu *m, bool error, const char *text)
{
    snprintf(m->message, sizeof m->message, "%s", text);
    m->error = error;
}

/* ---- Fichiers ---- */

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

static bool has_ext(const char *name, const char *ext)
{
    size_t n = strlen(name);
    if (n < 5 || name[n - 4] != '.') return false;
    for (int i = 0; i < 3; i++) if (lower(name[n - 3 + i]) != ext[i]) return false;
    return true;
}

static bool is_wanted(const char *name, int kind)
{
    if (kind == MM_SCAN_WAV) return has_ext(name, "wav") || has_ext(name, "tap");
    if (kind == MM_SCAN_GAME) return has_ext(name, "m65") || has_ext(name, "dmp");
    return has_ext(name, "img") || has_ext(name, "dsk");
}

static int name_cmp(const char *a, const char *b)
{
    for (; *a && lower(*a) == lower(*b); a++, b++) {}
    return (unsigned char)lower(*a) - (unsigned char)lower(*b);
}

typedef struct { mt_menu *m; const char *prefix; int first; int kind; } scan_ctx;

static bool scan_entry(const neo_dirent_t *e, void *user)
{
    scan_ctx *c = user;
    mt_menu *m = c->m;
    if (e->dir || e->hidden || !is_wanted(e->name, c->kind) || m->nfiles >= MM_FILES) return m->nfiles < MM_FILES;
    mm_file f;
    snprintf(f.name, sizeof f.name, "%s%s", c->prefix, e->name);
    f.size = e->size;
    int i = m->nfiles++;                     /* tri par insertion, à l'intérieur du volume */
    while (i > c->first && name_cmp(m->files[i - 1].name + strlen(c->prefix), e->name) > 0) {
        m->files[i] = m->files[i - 1];
        i--;
    }
    m->files[i] = f;
    return true;
}

int mm_scan(mt_menu *m)
{
    return mm_scan_kind(m, MM_SCAN_DISK);
}

int mm_scan_kind(mt_menu *m, int kind)
{
    m->nfiles = 0;
    scan_ctx c = { m, "", 0, kind };
    m->usb = neo_storage_ready(NEO_VOL_USB);
    if (m->usb) neo_storage_list(NEO_VOL_USB, "/", scan_entry, &c);
    m->net = neo_storage_ready(NEO_VOL_NET);
    if (m->net) {
        c.prefix = NEO_NET_PREFIX "/";
        c.first = m->nfiles;
        neo_storage_list(NEO_VOL_NET, "/", scan_entry, &c);
    }
    return m->nfiles;
}

/* Nom affiché d'un chemin : sans « net:/ » */
static const char *short_name(const char *path)
{
    size_t n = sizeof NEO_NET_PREFIX - 1;
    if (!strncmp(path, NEO_NET_PREFIX, n)) path += n;
    if (*path == '/') path++;
    return path;
}

/* ---- Touches ---- */

static int list_len(const mt_menu *m)
{
    if (m->page == MM_PAGE_BROWSE) return m->nfiles + 1;      /* + « éjecter » */
    if (m->page == MM_PAGE_GAMES) return m->ngames;
    item it[16];
    return main_items(m, it);
}

static void clamp_scroll(mt_menu *m)
{
    if (m->cursor < m->scroll) m->scroll = m->cursor;
    if (m->cursor >= m->scroll + MM_VISIBLE) m->scroll = m->cursor - MM_VISIBLE + 1;
    if (m->scroll < 0) m->scroll = 0;
}

static void move(mt_menu *m, int key)
{
    int n = list_len(m);
    if (!n) return;
    switch (key) {
    case MM_KEY_UP:   m->cursor = (m->cursor + n - 1) % n; break;
    case MM_KEY_DOWN: m->cursor = (m->cursor + 1) % n; break;
    case MM_KEY_PGUP: m->cursor = m->cursor > MM_VISIBLE ? m->cursor - MM_VISIBLE : 0; break;
    case MM_KEY_PGDN: m->cursor = m->cursor + MM_VISIBLE < n ? m->cursor + MM_VISIBLE : n - 1; break;
    case MM_KEY_HOME: m->cursor = 0; break;
    case MM_KEY_END:  m->cursor = n - 1; break;
    default: break;
    }
    clamp_scroll(m);
}

static bool is_move(int key)
{
    return key == MM_KEY_UP || key == MM_KEY_DOWN || key == MM_KEY_PGUP || key == MM_KEY_PGDN ||
           key == MM_KEY_HOME || key == MM_KEY_END;
}

/* Entrée de la page principale d'où vient le sélecteur. */
static int back_cursor(const mt_menu *m)
{
    if (m->target >= 0) return m->target;
    item it[16];
    int n = main_items(m, it);
    for (int i = 0; i < n; i++)
        if ((m->target == MM_TARGET_TAPE && it[i].kind == IT_TAPE_PLAY) ||
            (m->target == MM_TARGET_GAMES && it[i].kind == IT_GAME_FILES))
            return i;
    return 0;
}

static void go_main(mt_menu *m, int cursor)
{
    m->page = MM_PAGE_MAIN;
    m->cursor = cursor;
    m->scroll = 0;
}

mm_action mm_key(mt_menu *m, int key)
{
    mm_action a = { MM_ACT_NONE, 0, 0, 0 };
    if (is_move(key)) { move(m, key); return a; }

    if (m->page == MM_PAGE_BROWSE) {
        if (key == MM_KEY_ESC || key == MM_KEY_LEFT || key == MM_KEY_BS) {
            go_main(m, back_cursor(m));
            return a;
        }
        if (key == MM_KEY_ENTER) {
            int back = back_cursor(m);
            if (m->target == MM_TARGET_GAMES) {
                if (m->cursor > 0) { a.type = MM_ACT_GAME_FILE; a.file = m->cursor - 1; }
            } else if (m->target == MM_TARGET_TAPE) {
                if (m->cursor == 0) a.type = MM_ACT_TAPE_EJECT;
                else { a.type = MM_ACT_TAPE_INSERT; a.file = m->cursor - 1; }
            } else {
                a.unit = m->target;
                if (m->cursor == 0) a.type = MM_ACT_EJECT;
                else { a.type = MM_ACT_INSERT; a.file = m->cursor - 1; }
            }
            go_main(m, back);
            return a;
        }
        if (key > ' ' && key < 0x7F) {                        /* saut au fichier suivant de cette initiale */
            for (int k = 1; k <= m->nfiles; k++) {
                int i = (m->cursor - 1 + k + m->nfiles) % m->nfiles;
                if (lower(short_name(m->files[i].name)[0]) == lower((char)key)) { m->cursor = i + 1; break; }
            }
            clamp_scroll(m);
        }
        return a;
    }

    if (m->page == MM_PAGE_GAMES) {
        if (key == MM_KEY_ESC || key == MM_KEY_LEFT || key == MM_KEY_BS) {
            item it[16];
            int n = main_items(m, it), c = 0;
            for (int i = 0; i < n; i++) if (it[i].kind == IT_GAMES) c = i;
            go_main(m, c);
            return a;
        }
        if (key == MM_KEY_ENTER && m->ngames) { a.type = MM_ACT_GAME; a.game = m->cursor; }
        int i = (key & 0x5F) - 'A';                        /* lettre du jeu, comme l'ancien menu */
        if (key >= 'A' && key <= 'z' && i >= 0 && i < m->ngames) { a.type = MM_ACT_GAME; a.game = i; m->cursor = i; }
        return a;
    }

    item it[16];
    int n = main_items(m, it);
    if (m->cursor >= n) m->cursor = 0;
    item cur = it[m->cursor];
    if (key == MM_KEY_ESC) { a.type = MM_ACT_RESUME; return a; }
    if (key >= '0' && key <= '7' && m->disks) { m->cursor = key - '0'; return a; }
    if (cur.kind == IT_UNIT) {
        a.unit = cur.unit;
        if (key == MM_KEY_ENTER || key == MM_KEY_RIGHT) {
            mm_scan(m);
            m->target = cur.unit;
            m->page = MM_PAGE_BROWSE;
            m->cursor = 0;                                     /* sur l'image en place, sinon « éjecter » */
            const char *path = m->disks->unit[cur.unit].path;
            for (int i = 0; i < m->nfiles; i++)
                if (path[0] && !strcmp(m->files[i].name, path)) m->cursor = i + 1;
            m->scroll = 0;
            clamp_scroll(m);
            if (!m->usb && !m->net) mm_message(m, true, "Ni clé USB ni réseau : aucune image à proposer");
        } else if (key == MM_KEY_DEL || key == MM_KEY_BS) a.type = MM_ACT_EJECT;
        else if (key == 'l' || key == 'L') a.type = MM_ACT_RO;
        else if (key == 'g' || key == 'G') a.type = MM_ACT_GEOMETRY;
        return a;
    }
    if (cur.kind == IT_TAPE_PLAY && (key == MM_KEY_DEL || key == MM_KEY_BS)) { a.type = MM_ACT_TAPE_EJECT; return a; }
    if (key != MM_KEY_ENTER && key != MM_KEY_RIGHT) return a;
    switch (cur.kind) {
    case IT_TAPE_PLAY:
        mm_scan_kind(m, MM_SCAN_WAV);
        m->target = MM_TARGET_TAPE;
        m->page = MM_PAGE_BROWSE;
        m->cursor = 0;
        for (int i = 0; i < m->nfiles; i++)
            if (m->tape_name && m->tape_name[0] && !strcmp(m->files[i].name, m->tape_name)) m->cursor = i + 1;
        m->scroll = 0;
        clamp_scroll(m);
        if (!m->usb && !m->net) mm_message(m, true, "Ni clé USB ni réseau : aucune bande à proposer");
        break;
    case IT_TAPE_REC: a.type = MM_ACT_TAPE_RECORD; break;
    case IT_KEYBOARD: a.type = MM_ACT_KEYBOARD; break;
    case IT_GAME_FILES:
        mm_scan_kind(m, MM_SCAN_GAME);
        m->target = MM_TARGET_GAMES;
        m->page = MM_PAGE_BROWSE;
        m->cursor = m->nfiles ? 1 : 0;
        m->scroll = 0;
        if (!m->usb && !m->net) mm_message(m, true, "Ni clé USB ni réseau : aucun jeu à proposer");
        break;
    case IT_GAMES:  m->page = MM_PAGE_GAMES; m->cursor = 0; m->scroll = 0; break;
    case IT_RESCAN: a.type = MM_ACT_RESCAN; break;
    case IT_RESET:  a.type = MM_ACT_RESET; break;
    default:        a.type = MM_ACT_RESUME; break;
    }
    return a;
}

/* ---- Dessin ---- */

#define BG        OSD_ATTR(OSD_WHITE, OSD_BLUE)
#define TITLE     OSD_ATTR(OSD_YELLOW, OSD_BLUE)
#define FRAME     OSD_ATTR(OSD_CYAN, OSD_BLUE)
#define HEAD      OSD_ATTR(OSD_CYAN, OSD_BLUE)
#define DIM       OSD_ATTR(OSD_CYAN, OSD_BLUE)
#define SEL       OSD_ATTR(OSD_BLACK, OSD_CYAN)
#define OK        OSD_ATTR(OSD_GREEN, OSD_BLUE)
#define ERR       OSD_ATTR(OSD_RED, OSD_BLUE)
#define WARN      OSD_ATTR(OSD_YELLOW, OSD_BLUE)

#define LEFT      4
#define WIDTH     (OSD_COLS - 2 * LEFT)
#define TOP       6

static void line_sel(osd_surface_t *s, int row, bool sel)
{
    if (sel) osd_fill(s, row, LEFT + 1, 1, WIDTH - 2, SEL);
}

static void put(osd_surface_t *s, int row, int col, const char *t, uint8_t attr, bool sel)
{
    osd_puts(s, row, col, t, sel ? SEL : attr, LEFT + WIDTH - 2 - col);
}

static void size_text(char *out, int n, uint32_t size)
{
    snprintf(out, (size_t)n, "%u Ko", (unsigned)((size + 1023) / 1024));
}

static void draw_main(const mt_menu *m, osd_surface_t *s)
{
    item it[16];
    int n = main_items(m, it), row = TOP;
    char buf[128];
    if (m->disks) {
        osd_puts(s, row++, LEFT + 2, "Disquettes TANDOS (unité = lecteur × 2 + face)", HEAD, -1);
        row++;
    }
    for (int i = 0; i < n; i++) {
        bool sel = i == m->cursor;
        if (it[i].kind == IT_UNIT) {
            int u = it[i].unit;
            const dk_unit *du = &m->disks->unit[u];
            line_sel(s, row, sel);
            snprintf(buf, sizeof buf, "%d:", u);
            put(s, row, LEFT + 2, buf, TITLE, sel);
            osd_putc(s, row, LEFT + 5, OSD_FLOP_L, sel ? SEL : FRAME);
            osd_putc(s, row, LEFT + 6, OSD_FLOP_R, sel ? SEL : FRAME);
            snprintf(buf, sizeof buf, "lecteur %d face %d", u >> 1, u & 1);
            put(s, row, LEFT + 8, buf, DIM, sel);
            if (!du->path[0]) put(s, row, LEFT + 27, "(vide)", DIM, sel);
            else {
                put(s, row, LEFT + 27, dk_name(m->disks, u), BG, sel);
                int c = LEFT + 62;
                if (!strncmp(du->path, NEO_NET_PREFIX, sizeof NEO_NET_PREFIX - 1)) { put(s, row, c, "réseau", DIM, sel); }
                else put(s, row, c, "clé USB", DIM, sel);
                c += 9;
                if (du->pending) { put(s, row, c, "en attente", WARN, sel); c += 11; }
                else if (dk_failed(m->disks, u)) { put(s, row, c, "erreur d'accès", ERR, sel); c += 15; }
                if (du->ro || du->forced_ro) {
                    osd_putc(s, row, c, OSD_LOCK, sel ? SEL : WARN);
                    put(s, row, c + 2, du->forced_ro ? "lecture seule (fichier)" : "lecture seule", WARN, sel);
                    c += du->forced_ro ? 26 : 16;
                }
                if (du->spt) { snprintf(buf, sizeof buf, "%d secteurs", du->spt); put(s, row, c, buf, DIM, sel); }
            }
            row++;
            if (u == TD_UNITS - 1) row++;
            continue;
        }
        if (it[i].kind == IT_TAPE_PLAY || it[i].kind == IT_TAPE_REC) {
            bool play = it[i].kind == IT_TAPE_PLAY;
            if (play) { osd_puts(s, row++, LEFT + 2, "Cassette (TANEX : XBUG D, F ; BASIC SAVE, LOAD)", HEAD, -1); }
            line_sel(s, row, sel);
            osd_putc(s, row, LEFT + 5, OSD_TAPE_L, sel ? SEL : FRAME);
            osd_putc(s, row, LEFT + 6, OSD_TAPE_R, sel ? SEL : FRAME);
            put(s, row, LEFT + 8, play ? "lecture" : "enregistrement", DIM, sel);
            const char *name = play ? m->tape_name : m->rec_name;
            if (!name || !name[0]) put(s, row, LEFT + 27, play ? "(aucune bande)" : "(arrêté : Entrée pour enregistrer)", DIM, sel);
            else {
                put(s, row, LEFT + 27, short_name(name), BG, sel);
                if (play) {
                    snprintf(buf, sizeof buf, "%s %u:%02u", m->tape_playing ? "défile" : "fin", (unsigned)(m->tape_seconds / 60),
                             (unsigned)(m->tape_seconds % 60));
                    put(s, row, LEFT + 62, buf, m->tape_playing ? OK : DIM, sel);
                } else put(s, row, LEFT + 62, "en cours (Entrée : arrêter)", ERR, sel);
            }
            row++;
            if (!play) row++;
            continue;
        }
        if (it[i].kind == IT_KEYBOARD) {
            line_sel(s, row, sel);
            osd_putc(s, row, LEFT + 2, OSD_TRI_R, sel ? SEL : FRAME);
            put(s, row, LEFT + 4, "Clavier :", BG, sel);
            put(s, row, LEFT + 14, m->azerty ? "AZERTY (français)" : "QWERTY (US)", TITLE, sel);
            put(s, row, LEFT + 34, "Entrée : changer", DIM, sel);
            row++;
            continue;
        }
        if (it[i].kind == IT_GAME_FILES) {
            line_sel(s, row, sel);
            osd_putc(s, row, LEFT + 2, OSD_TRI_R, sel ? SEL : FRAME);
            put(s, row, LEFT + 4, "Jeux de la clé USB et du réseau (.m65, .dmp)", BG, sel);
            row++;
            continue;
        }
        static const char *const labels[] = { "", "Jeux intégrés", "Relire la clé USB et le réseau",
                                              "Réinitialiser le Microtan (F12)", "Reprendre (Échap)" };
        line_sel(s, row, sel);
        osd_putc(s, row, LEFT + 2, OSD_TRI_R, sel ? SEL : FRAME);
        put(s, row, LEFT + 4, labels[it[i].kind], BG, sel);
        if (it[i].kind == IT_GAMES) {
            snprintf(buf, sizeof buf, "(%d)", m->ngames);
            put(s, row, LEFT + 4 + osd_strlen(labels[IT_GAMES]) + 1, buf, DIM, sel);
        }
        row++;
    }
}

static void draw_browse(const mt_menu *m, osd_surface_t *s)
{
    char buf[128];
    if (m->target == MM_TARGET_TAPE) snprintf(buf, sizeof buf, "Cassette — choisir une bande (.wav) ou un .tap (chargé aussitôt en RAM)");
    else if (m->target == MM_TARGET_GAMES) snprintf(buf, sizeof buf, "Jeux — choisir un instantané (.m65, .dmp) : le Microtan redémarre dessus");
    else snprintf(buf, sizeof buf, "Unité %d: (lecteur %d face %d) — choisir une image", m->target, m->target >> 1,
                  m->target & 1);
    osd_puts(s, TOP, LEFT + 2, buf, HEAD, -1);
    for (int k = 0; k < MM_VISIBLE; k++) {
        int i = m->scroll + k, row = TOP + 2 + k;
        if (i > m->nfiles) break;
        bool sel = i == m->cursor;
        line_sel(s, row, sel);
        if (i == 0) {
            put(s, row, LEFT + 4, m->target == MM_TARGET_TAPE ? "(aucune : retirer la bande)"
                                : m->target == MM_TARGET_GAMES ? "(retour)" : "(aucune : éjecter)", DIM, sel);
            continue;
        }
        const mm_file *f = &m->files[i - 1];
        bool net = !strncmp(f->name, NEO_NET_PREFIX, sizeof NEO_NET_PREFIX - 1);
        osd_putc(s, row, LEFT + 2, net ? OSD_DOT : OSD_USB_L, sel ? SEL : FRAME);
        if (!net) osd_putc(s, row, LEFT + 3, OSD_USB_R, sel ? SEL : FRAME);
        put(s, row, LEFT + 5, short_name(f->name), BG, sel);
        size_text(buf, sizeof buf, f->size);
        put(s, row, LEFT + 70, buf, DIM, sel);
        put(s, row, LEFT + 82, net ? "réseau" : "clé USB", DIM, sel);
    }
    if (m->nfiles > MM_VISIBLE) {
        snprintf(buf, sizeof buf, "%d-%d / %d", m->scroll + 1,
                 m->scroll + MM_VISIBLE < m->nfiles + 1 ? m->scroll + MM_VISIBLE : m->nfiles + 1, m->nfiles + 1);
        osd_puts(s, TOP + 3 + MM_VISIBLE, LEFT + 4, buf, DIM, -1);
    }
}

static void draw_games(const mt_menu *m, osd_surface_t *s)
{
    osd_puts(s, TOP, LEFT + 2, "Jeux intégrés (le Microtan redémarre sur le jeu)", HEAD, -1);
    for (int k = 0; k < MM_VISIBLE && m->scroll + k < m->ngames; k++) {
        int i = m->scroll + k, row = TOP + 2 + k;
        bool sel = i == m->cursor;
        char buf[8];
        line_sel(s, row, sel);
        snprintf(buf, sizeof buf, "%c", 'A' + i);
        put(s, row, LEFT + 2, buf, TITLE, sel);
        put(s, row, LEFT + 5, m->games[i], BG, sel);
    }
}

void mm_draw(const mt_menu *m, osd_surface_t *s)
{
    osd_clear(s, BG);
    osd_puts_big(s, 1, LEFT, m->title ? m->title : "MICROTAN 65", TITLE);
    osd_puts(s, 2, OSD_COLS - LEFT - 14, "Neo6502 · F1", DIM, -1);
    osd_frame(s, 4, LEFT, OSD_ROWS - 8, WIDTH, FRAME, NULL, FRAME);
    if (m->page == MM_PAGE_BROWSE) draw_browse(m, s);
    else if (m->page == MM_PAGE_GAMES) draw_games(m, s);
    else draw_main(m, s);

    char buf[128];
    int row = OSD_ROWS - 3;
    osd_putc(s, row, LEFT + 2, OSD_USB_L, FRAME);
    osd_putc(s, row, LEFT + 3, OSD_USB_R, FRAME);
    osd_puts(s, row, LEFT + 5, m->usb ? "clé USB présente" : "pas de clé USB", m->usb ? OK : DIM, -1);
    if (m->net) snprintf(buf, sizeof buf, "réseau : net: sur %s", m->net_label ? m->net_label : "TNFS");
    else snprintf(buf, sizeof buf, "réseau : absent%s%s", m->net_label && *m->net_label ? " (" : "",
                  m->net_label && *m->net_label ? m->net_label : "");
    if (!m->net && m->net_label && *m->net_label) strncat(buf, ")", sizeof buf - strlen(buf) - 1);
    osd_puts(s, row, LEFT + 30, buf, m->net ? OK : DIM, -1);
    if (m->message[0]) osd_puts(s, OSD_ROWS - 6, LEFT + 2, m->message, m->error ? ERR : OK, WIDTH - 4);
    const char *help = m->page == MM_PAGE_BROWSE ? "Haut, Bas : choisir · lettre : aller à · Entrée : insérer · Échap : retour"
                     : m->page == MM_PAGE_GAMES  ? "Haut, Bas : choisir · Entrée ou lettre : lancer · Échap : retour"
                     : m->disks ? "Haut, Bas : choisir · Entrée : image · Suppr : éjecter · L : lecture seule · G : géométrie · Échap : reprendre"
                                : "Haut, Bas : choisir · Entrée : valider · Échap : reprendre";
    osd_puts(s, OSD_ROWS - 2, LEFT, help, DIM, WIDTH);
}

void mm_surface_text(const osd_surface_t *s, char *out)
{
    for (int r = 0; r < OSD_ROWS; r++) {
        for (int c = 0; c < OSD_COLS; c++) {
            uint8_t ch = s->ch[r][c];
            *out++ = ch >= 0x20 && ch < 0x7F ? (char)ch : ch >= 0xC0 ? 'e' : ch == OSD_HLINE ? '-' :
                     ch == OSD_VLINE ? '|' : ch == 0xA0 || ch < 0x20 ? ' ' : '*';
        }
        *out++ = '\n';
    }
    *out = 0;
}
