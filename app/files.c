/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Projects and voice presets as files over USB (DESIGN.md decision 48; fm1-base's companion services, app.h APP_FILES,
 * fm1-base docs/COMPANION.md). Files 0..7: project-1 .. project-8, a slot as saved (proj/projfile.h: its project and
 * the scenes with anything in them; empty for a slot never saved, its example aside). Files 8..39: preset-01 ..
 * preset-32 (empty: unused). The names stay whatever is in them, so a backup's zip goes back by name.
 *   Read at any time. A write comes into XDATA1 (a project's file is up to 43.7 KB: no RAM for it), its sectors erased
 *   as it reaches them; at its commit it is checked as a load checks a slot (open_data on the staged bytes in place:
 *   the project and every scene, an older format upgraded), and only then saved into the slot, if the store has room
 *   for all of it (store_fits); the slot's objects it leaves out emptied. A preset replaces the one there.
 *   A delete empties the slot (slots 1-2 show their example again) or the preset.
 *   Not while playing, a project asked for, or a backup streaming (app_file_busy: the companion says busy).
 *   The working project's own slot written or emptied: the project stays as it is, changed (*), and a SAVE into the
 *   slot asks first (proj_usb).
 * The 0xF00 rule of XDATA1 (plat.h: the update loader clears a record it finds there at a start): a staged file is
 * read at its commit and never again, so a start between leaves nothing to keep. Part of app.c (the unity build,
 * after ui/common.c). */

#define NFILES (NPROJ + NPRESETS)
#define STAGE PLAT_XDATA1_LO                     /* an upload as it comes: XDATA1's first sectors */
#define STAGE_SECTORS 11u
#define SECTOR 4096u
_Static_assert(PF_PROJ_MAX <= STAGE_SECTORS * SECTOR && STAGE + STAGE_SECTORS * SECTOR <= PLAT_XDATA1_HI,
               "a project's file fits the staging area");
_Static_assert(PF_PART_MAX <= PLAT_STORE_MAX && PF_PRESET_SIZE <= PLAT_STORE_MAX, "a part fits app_io_buf");

static char file_name[12];                       /* (app_file's: valid until its next call) */
static struct {
    uint32_t file, size, erased;                 /* the file coming, its size, the sectors erased so far */
    uint8_t on;
} stage;

static uint32_t part_obj(uint32_t s, uint32_t id)   /* slot s's part id (projfile.h): its object */
{
    return id == 0u ? OBJ_PROJ0 + 2u * s : scn_obj(s, id - 1u);
}

/* what slot s holds: each part's length, 0 none. Looked up once (io_slot, until a save or a restore: io_forget): on the
 * FM-1 each part's lookup reads the pool's headers and checks its payload, ~55 ms a project of 16 KB, and the companion
 * asks the lengths at every piece it reads, 64 of them in a sum of that project */
static void slot_parts(uint32_t s, uint32_t *len)
{
    uint32_t id;
    if (io_slot != (int32_t)s) {
        for (id = 0; id < PF_NPART; id++) {
            int n = plat_store_size(part_obj(s, id));
            io_parts[id] = n > 0 ? (uint32_t)n : 0u;
        }
        io_slot = (int32_t)s;
        io_scans++;
    }
    for (id = 0; id < PF_NPART; id++)
        len[id] = io_parts[id];
}

static int part_load(void *ctx, uint32_t id, uint8_t *dst, uint32_t max)   /* pf_read's: into app_io_buf, once */
{
    uint32_t obj = part_obj(*(const uint32_t *)ctx, id);
    if (io_obj == (int32_t)obj && dst == app_io_buf)
        return io_len;
    io_obj = -1;
    io_len = plat_store_load(obj, dst, max);
    if (io_len >= 0 && dst == app_io_buf)
        io_obj = (int32_t)obj;
    return io_len;
}

static void file_text(uint32_t i, char *t, int with_name)   /* "PROJECT 3 MYSONG", "PRESET 07 BASS PLUCK" */
{
    char n[NAME_LEN + 1];
    uint32_t k = i < NPROJ ? i + 1u : i - NPROJ + 1u;
    t[0] = 0;
    text_cat(t, i < NPROJ ? "PROJECT " : "PRESET ");
    n[0] = (char)('0' + k / 10u), n[1] = (char)('0' + k % 10u), n[2] = 0;
    text_cat(t, k < 10u && i < NPROJ ? n + 1 : n);
    if (!with_name)
        return;
    name_text(i < NPROJ ? slot_name[i] : preset(i - NPROJ)->name, n);
    if (n[0] && (i >= NPROJ || (slot_used >> i & 1u))) {
        text_cat(t, " ");
        text_cat(t, n);
    }
}

uint32_t app_file_count(void) { return NFILES; }

int app_file(uint32_t i, plat_file_info_t *f)
{
    uint32_t k;
    if (i >= NFILES)
        return -1;
    f->name = file_name;
    f->flags = PLAT_FF_READ | PLAT_FF_WRITE | PLAT_FF_DELETE;
    if (i < NPROJ) {
        uint32_t len[PF_NPART];
        file_name[0] = 0;
        text_cat(file_name, "project-");
        file_name[8] = (char)('1' + i), file_name[9] = 0;
        slot_parts(i, len);
        f->kind = PLAT_FK_PROJECT;
        f->size = pf_size(len);
        f->room = PF_PROJ_MAX;
    } else {
        k = i - NPROJ + 1u;
        file_name[0] = 0;
        text_cat(file_name, "preset-");
        file_name[7] = (char)('0' + k / 10u), file_name[8] = (char)('0' + k % 10u), file_name[9] = 0;
        f->kind = PLAT_FK_PRESET;
        f->size = preset(i - NPROJ)->used ? PF_PRESET_SIZE : 0u;
        f->room = PF_PRESET_SIZE;
    }
    return 0;
}

int app_file_read(uint32_t i, uint32_t off, uint8_t *dst, uint32_t n)
{
    uint32_t k;
    if (i < NPROJ) {
        pf_src_t src;
        slot_parts(i, src.len);
        src.load = part_load;
        src.ctx = &i;
        src.buf = app_io_buf;
        return pf_read(&src, off, dst, n) == (int)n ? 0 : -1;
    }
    if (i >= NFILES || !preset(i - NPROJ)->used || off > PF_PRESET_SIZE || n > PF_PRESET_SIZE - off)
        return -1;
    io_obj = -1;
    pf_preset_make(preset(i - NPROJ), app_io_buf);
    for (k = 0; k < n; k++)
        dst[k] = app_io_buf[off + k];
    return 0;
}

int app_file_busy(void) { return clk.running || pjsw.on || save_hold; }

int app_file_begin(uint32_t i, uint32_t size)
{
    stage.on = 0;
    if (i >= NFILES || size > (i < NPROJ ? PF_PROJ_MAX : PF_PRESET_SIZE))
        return -1;
    stage.file = i;
    stage.size = size;
    stage.erased = 0;
    stage.on = 1;
    return 0;
}

int app_file_write(uint32_t i, uint32_t off, const uint8_t *src, uint32_t n)
{
    int rc = 0;
    if (!stage.on || stage.file != i || off > stage.size || n > stage.size - off)
        return -1;
    flash_pace = 1;                              /* (the flash's windows wait for the render: decision 21) */
    while (!rc && stage.erased * SECTOR < off + n)
        if (!(rc = plat_data_erase(STAGE + stage.erased * SECTOR)))
            stage.erased++;
    if (!rc && n)
        rc = plat_data_write(STAGE + off, src, n);
    flash_pace = 0;
    if (rc)
        stage.on = 0;
    return rc ? -1 : 0;
}

static int file_refused(uint32_t i, int r)       /* a file that does not load: nothing changed */
{
    char t[24];
    file_text(i, t, 0);
    app_say(r == PF_KIND ? (i < NPROJ ? "NOT A PROJECT" : "NOT A PRESET") : r == PF_NEWER ? "NEWER FORMAT" :
            "FILE DAMAGED", t);
    return -1;
}

static void file_done(uint32_t i, const char *what, int with_name)   /* the slot or the preset changed over USB */
{
    char t[24];
    if (i < NPROJ) {
        if (saved_slot == i)                     /* (its objects are not the working project's now: the next save
                                                  * writes them all) */
            saved_slot = PROJ_NONE;
        if (set.proj == i) {
            set_dirty = 1;
            proj_usb = 1;
        }
        slots_scan();
    }
    file_text(i, t, with_name);
    app_say(what, t);
}

static int proj_in(uint32_t s, const uint8_t *f, uint32_t size)   /* a project's file into slot s */
{
    pf_parts_t pp;
    const uint8_t *sc[NSCENES - 1u];
    uint32_t sclen[NSCENES - 1u], id, k, fresh = 0, again = 0, ndel = 0;
    int r = pf_check(f, size, PF_MAGIC_PROJ, &pp), ok = 1;
    if (r != PF_OK)
        return file_refused(s, r);
    for (k = 1; k < NSCENES; k++) {
        sc[k - 1u] = pp.p[1u + k];
        sclen[k - 1u] = pp.len[1u + k];
    }
    r = open_data(pp.p[0], pp.len[0], pp.p[1], pp.len[1], sc, sclen, NSCENES - 1u);   /* (as a load would: pbuf, sbuf) */
    psrc_reset(PS_INIT);                         /* (not left reading the staging area) */
    if (!r)
        return file_refused(s, PF_DAMAGED);
    for (id = 0; id < PF_NPART; id++) {
        int there = plat_store_size(part_obj(s, id)) >= 0;
        if (pp.p[id]) {
            again += there ? 1u : 0u;
            fresh += there ? 0u : 1u;
        } else if (there) {
            ndel++;
        }
    }
    if (!store_fits(fresh, again, ndel)) {
        char t[24];
        file_text(s, t, 0);
        app_say("STORE FULL", t);
        return -1;
    }
    if (saved_slot == s)
        saved_slot = PROJ_NONE;
    for (id = 0; ok && id < PF_NPART; id++)      /* the objects it leaves out first: their sectors back */
        if (!pp.p[id] && plat_store_size(part_obj(s, id)) >= 0)
            ok = store_save(part_obj(s, id), app_io_buf, 0) == 0;
    for (id = 0; ok && id < PF_NPART; id++)
        if (pp.p[id]) {
            for (k = 0; k < pp.len[id]; k++)     /* (a save's source in RAM) */
                app_io_buf[k] = pp.p[id][k];
            ok = store_save(part_obj(s, id), app_io_buf, pp.len[id]) == 0;
        }
    file_done(s, ok ? "RECEIVED" : "WRITE FAILED", ok);
    return ok ? 0 : -1;
}

static int preset_in(uint32_t i, const uint8_t *f, uint32_t size)   /* a preset's file into preset i */
{
    vpreset_t was = *preset(i);
    int r = pf_preset_take(f, size, preset(i));
    if (r != PF_OK) {
        *preset(i) = was;
        return file_refused(NPROJ + i, r);
    }
    if (!presets_write(i)) {
        *preset(i) = was;
        file_done(NPROJ + i, "WRITE FAILED", 0);
        return -1;
    }
    file_done(NPROJ + i, "RECEIVED", 1);
    return 0;
}

int app_file_commit(uint32_t i, uint32_t size, uint32_t crc)
{
    const uint8_t *f = plat_data(STAGE);
    if (!stage.on || stage.file != i || stage.size != size || i >= NFILES)
        return -1;
    stage.on = 0;
    if (!f || pf_crc(0, f, size) != crc)         /* (what the flash holds, as it came) */
        return -2;
    return i < NPROJ ? proj_in(i, f, size) : preset_in(i - NPROJ, f, size);
}

int app_file_delete(uint32_t i)
{
    uint32_t id;
    int ok = 1;
    if (i >= NFILES)
        return -1;
    if (stage.on && stage.file == i)
        stage.on = 0;
    if (i < NPROJ) {
        if (saved_slot == i)
            saved_slot = PROJ_NONE;
        for (id = 0; ok && id < PF_NPART; id++)  /* (the project first: the slot is empty from there on) */
            if (plat_store_size(part_obj(i, id)) >= 0)
                ok = store_save(part_obj(i, id), app_io_buf, 0) == 0;
    } else {
        vpreset_t was = *preset(i - NPROJ);
        preset_clear(preset(i - NPROJ));
        if (!(ok = presets_write(i - NPROJ)))
            *preset(i - NPROJ) = was;
    }
    file_done(i, ok ? "DELETED" : "DELETE FAILED", 0);
    return ok ? 0 : -1;
}
