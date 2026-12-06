/* ctl_map.c -- user control remapping (see ctl_map.h, docs/CONTROL-REMAP.md).
 *
 * Pure: no PSP headers, no globals.  Compiled into the EBOOT and, unchanged,
 * into the host test. */
#include <stdio.h>
#include <string.h>

#include "ctl_map.h"
#include "fe_util.h"
#include "fe_evt.h"

/* CONFIG.INI load and save run at boot and from menus only: linked in the
 * cold tail (psp/cold_tail.ld), so their size moves no pinned region. */
#define CTL_COLD __attribute__((section(".text.fe_cold")))

/* libretro joypad ids (libretro.h RETRO_DEVICE_ID_JOYPAD_*). */
enum { RJ_B = 0, RJ_SELECT = 2, RJ_START = 3, RJ_UP = 4, RJ_DOWN = 5,
       RJ_LEFT = 6, RJ_RIGHT = 7, RJ_A = 8, RJ_L = 10, RJ_R = 11 };

/* THE TABLE.  Order is menu order and the conflict tie-break.  Keys are part
 * of the CONFIG.INI format: renaming one orphans every player's binding for
 * it (the old key would be reported cfg_unknown and the action would quietly
 * return to its default), so treat them as an interface.
 *
 * How each default reproduces 3.0 exactly (pad = g_pad, new = pad_new):
 *   game buttons  `if (pad & bind) mask |= 1 << id` == the old if-chain;
 *                 its btn_swap branch is now an explicit bind_a/bind_b
 *                 pair, written by the load-time migration (ctl_load_ini).
 *   FF            ctl_held(pad, SQUARE)          == (pad & SQUARE) != 0
 *                 ctl_edge(pad, new, SQUARE)     == (new & SQUARE) != 0
 *                 no default shortcut contains SQUARE, so YIELD never fires.
 *   Video preset  ctl_edge(pad, new, TRIANGLE)   == (new & TRIANGLE) != 0
 *                 (no YIELD: 3.0 cycled the preset even on SELECT+TRIANGLE,
 *                 and the defaults must not change that.)
 *   Quick save    ctl_trigger(pad, new, SELECT|L) == SELECT held && new L,
 *                 and YIELD to the L+R+SELECT screenshot == "R not held".
 *   Quick load    the same with L and R exchanged.
 *   Screenshot    ctl_edge(pad, new, L|R|SELECT) && !(pad & START & ~bind)
 *                 == the ADR-0069 chord test; nothing contains it.
 *   Pause screen  ctl_trigger(pad, new, SELECT|TRIANGLE) == SELECT held &&
 *                 new TRIANGLE; nothing contains it.
 *   Mystery Gift  mgift_shortcut_update_chord(.., SELECT|DOWN, ..) with
 *                 conflicts = every other bindable button == the old list.
 *   Catch test    ctl_held(pad, L|R|UP|TRIANGLE); bisect builds only. */
static const ctl_action_info INFO[CTL_ACTIONS] = {
   { "bind_a",            "A",              CTL_CIRCLE,   RJ_A,      CTL_F_GAME },
   { "bind_b",            "B",              CTL_CROSS,    RJ_B,      CTL_F_GAME },
   { "bind_l",            "L",              CTL_L,        RJ_L,      CTL_F_GAME },
   { "bind_r",            "R",              CTL_R,        RJ_R,      CTL_F_GAME },
   { "bind_start",        "Start",          CTL_START,    RJ_START,  CTL_F_GAME },
   { "bind_select",       "Select",         CTL_SELECT,   RJ_SELECT, CTL_F_GAME },
   { "bind_up",           "Up",             CTL_UP,       RJ_UP,     CTL_F_GAME },
   { "bind_down",         "Down",           CTL_DOWN,     RJ_DOWN,   CTL_F_GAME },
   { "bind_left",         "Left",           CTL_LEFT,     RJ_LEFT,   CTL_F_GAME },
   { "bind_right",        "Right",          CTL_RIGHT,    RJ_RIGHT,  CTL_F_GAME },
   { "bind_ff",           "Fast-forward",   CTL_SQUARE,   0,         CTL_F_YIELD },
#ifdef REWIND
   { "bind_video",        "Video preset",   0,            0,         0 },
#else
   { "bind_video",        "Video preset",   CTL_TRIANGLE, 0,         0 },
#endif
   { "bind_quicksave",    "Quick save",     CTL_SELECT | CTL_L, 0,   CTL_F_YIELD },
   { "bind_quickload",    "Quick load",     CTL_SELECT | CTL_R, 0,   CTL_F_YIELD },
   { "bind_screenshot",   "Screenshot",     CTL_L | CTL_R | CTL_SELECT, 0,
                                                                     CTL_F_YIELD },
   { "bind_pause",        "Pause screen",   CTL_SELECT | CTL_TRIANGLE, 0,
                                                                     CTL_F_YIELD },
   { "bind_mystery_gift", "Mystery Gift",   CTL_SELECT | CTL_DOWN, 0, 0 },
   { "bind_catch_test",   "Crash self-test",
                          CTL_L | CTL_R | CTL_UP | CTL_TRIANGLE, 0,  CTL_F_YIELD },
#ifdef REWIND
   /* Yields to any longer chord that contains it: SELECT+TRIANGLE is the
    * pause screen, not a rewind. */
   { "bind_rewind",       "Rewind",         CTL_TRIANGLE, 0,         CTL_F_YIELD },
#endif
   /* Turbo buttons: unbound, and LAST (ctl_map.h).  retro_id is the game
    * button the pulse presses. */
   { "bind_turbo_a",      "Turbo A",        0,            RJ_A,      CTL_F_TURBO },
   { "bind_turbo_a2",     "Turbo A (2)",    0,            RJ_A,      CTL_F_TURBO },
   { "bind_turbo_b",      "Turbo B",        0,            RJ_B,      CTL_F_TURBO },
   { "bind_turbo_b2",     "Turbo B (2)",    0,            RJ_B,      CTL_F_TURBO },
};

/* CONFIG.INI keys of each turbo action's rate and mode. */
static const char *const TURBO_KEYS[CTL_TURBO_N][2] = {
   { "turbo_a_rate",  "turbo_a_mode"  },
   { "turbo_a2_rate", "turbo_a2_mode" },
   { "turbo_b_rate",  "turbo_b_mode"  },
   { "turbo_b2_rate", "turbo_b2_mode" },
};

/* Display / CONFIG.INI order: modifiers first, so a chord reads the way it
 * is pressed ("SELECT+L": hold SELECT, press L). */
static const struct { unsigned bit; const char *name; } BUTTONS[CTL_NBUTTONS] = {
   { CTL_SELECT, "SELECT" }, { CTL_START, "START" },
   { CTL_L, "L" }, { CTL_R, "R" },
   { CTL_UP, "UP" }, { CTL_DOWN, "DOWN" },
   { CTL_LEFT, "LEFT" }, { CTL_RIGHT, "RIGHT" },
   { CTL_TRIANGLE, "TRIANGLE" }, { CTL_CIRCLE, "CIRCLE" },
   { CTL_CROSS, "CROSS" }, { CTL_SQUARE, "SQUARE" },
   /* The stick's directions last: the first twelve slots are 3.5.0's. */
   { CTL_STICK_UP, "STICK_UP" }, { CTL_STICK_DOWN, "STICK_DOWN" },
   { CTL_STICK_LEFT, "STICK_LEFT" }, { CTL_STICK_RIGHT, "STICK_RIGHT" },
};

const ctl_action_info *ctl_info(int a)
{
   return (a >= 0 && a < CTL_ACTIONS) ? &INFO[a] : NULL;
}

int ctl_available(int a)
{
   if (a < 0 || a >= CTL_ACTIONS)
      return 0;
#ifndef GPSP_CATCH_SELFTEST
   if (a == CTL_SC_CATCH)
      return 0;
#endif
#ifndef GBADHOC_MGIFT
   /* MGIFT=0 (psp/Makefile): no Mystery Gift, so no hidden binding that
    * steals SELECT+DOWN or writes bind_mystery_gift = NONE (MF1). */
   if (a == CTL_SC_MGIFT)
      return 0;
#endif
   return 1;
}

/* The default `a` resolves to while a config is being LOADED.  `legacy_swap`
 * is nonzero only inside ctl_load_ini(), for a config that still relies on
 * 3.0's btn_swap (see there); everywhere else the factory table is the only
 * default there is. */
static unsigned load_default(int a, int legacy_swap)
{
   if (!ctl_available(a))
      return 0;
   if (legacy_swap && a == CTL_GAME_A)
      return CTL_CROSS;
   if (legacy_swap && a == CTL_GAME_B)
      return CTL_CIRCLE;
   return INFO[a].def;
}

unsigned ctl_default(int a)
{
   return load_default(a, 0);
}

static void defaults_in(ctl_map *m, int legacy_swap)
{
   int a;
   for (a = 0; a < CTL_ACTIONS; a++)
   {
      m->bind[a] = (uint16_t)load_default(a, legacy_swap);
      m->keep[a] = 0;
   }
   m->menu_home = CTL_MENU_START_SELECT;
   m->menu_keep = 0;
   m->video_off = 0;
   for (a = 0; a < CTL_GAME_COUNT; a++)
   {
      m->alt[a] = 0;
      m->alt_keep[a] = 0;
   }
   for (a = 0; a < CTL_TURBO_N; a++)
   {
      m->turbo_half[a] = CTL_TURBO_HALF_DEF;
      m->turbo_toggle[a] = 0;
      m->turbo_rate_keep[a] = 0;
      m->turbo_mode_keep[a] = 0;
   }
}

void ctl_defaults(ctl_map *m)
{
   defaults_in(m, 0);
}

void ctl_reset(ctl_map *m)
{
   int a;
   for (a = 0; a < CTL_ACTIONS; a++)
      m->bind[a] = (uint16_t)ctl_default(a);
   for (a = 0; a < CTL_GAME_COUNT; a++)
      m->alt[a] = 0;
   m->menu_home = CTL_MENU_START_SELECT;
   m->video_off = 0;
   for (a = 0; a < CTL_TURBO_N; a++)
   {
      m->turbo_half[a] = CTL_TURBO_HALF_DEF;
      m->turbo_toggle[a] = 0;
   }
}

int ctl_is_default(const ctl_map *m)
{
   int a;
   for (a = 0; a < CTL_ACTIONS; a++)
      if (ctl_available(a) && m->bind[a] != ctl_default(a))
         return 0;
   for (a = 0; a < CTL_TURBO_N; a++)
      if (m->turbo_half[a] != CTL_TURBO_HALF_DEF || m->turbo_toggle[a])
         return 0;
   return m->menu_home == CTL_MENU_START_SELECT && !m->video_off;
}

int ctl_popcount(unsigned mask)
{
   int n = 0;
   for (; mask; mask &= mask - 1)
      n++;
   return n;
}

int ctl_check(int a, unsigned mask)
{
   if (!ctl_available(a))
      return CTL_E_ACTION;
   if (!mask)
      return CTL_OK;
   if (mask & ~CTL_ALL)
      return CTL_E_BITS;
   if ((INFO[a].flags & (CTL_F_GAME | CTL_F_TURBO)) &&
       ctl_popcount(mask) != 1)
      return CTL_E_SINGLE;
   if ((mask & CTL_MENU_CHORD) == CTL_MENU_CHORD)
      return CTL_E_RESERVED;
   if (ctl_popcount(mask) > CTL_COMBO_MAX)
      return CTL_E_TOO_MANY;
   return CTL_OK;
}

const char *ctl_error_text(int err)
{
   switch (err)
   {
   case CTL_OK:         return "ok";
   case CTL_E_ACTION:   return "not available in this build";
   case CTL_E_BITS:     return "that button cannot be bound";
   case CTL_E_SINGLE:   return "this one takes a single button";
   case CTL_E_RESERVED: return "START+SELECT is reserved for the menu";
   case CTL_E_TOO_MANY: return "at most 4 buttons";
   default:             return "invalid";
   }
}

/* CONFIG.INI key of the menu button (ctl_map.menu_home). */
#define CTL_MENU_KEY "menu_button"

static int up(int c)
{
   return (c >= 'a' && c <= 'z') ? c - ('a' - 'A') : c;
}

/* Case-insensitive compare of [s, s+n) against a NUL-terminated name. */
static int name_eq(const char *s, size_t n, const char *name)
{
   size_t i;
   for (i = 0; i < n; i++)
      if (!name[i] || up((unsigned char)s[i]) != name[i])
         return 0;
   return name[n] == '\0';
}

/* Case-insensitive compare of `s`, surrounding blanks ignored, against an
 * upper-case word. */
static int ctl_word_eq(const char *s, const char *word)
{
   const char *e;
   while (*s == ' ' || *s == '\t')
      s++;
   e = s + strlen(s);
   while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' ||
                    e[-1] == '\n'))
      e--;
   return name_eq(s, (size_t)(e - s), word);
}

static unsigned button_bit(const char *s, size_t n)
{
   int i;
   for (i = 0; i < CTL_NBUTTONS; i++)
      if (name_eq(s, n, BUTTONS[i].name))
         return BUTTONS[i].bit;
   /* pspctrl.h spells the shoulders this way; accept it. */
   if (name_eq(s, n, "LTRIGGER")) return CTL_L;
   if (name_eq(s, n, "RTRIGGER")) return CTL_R;
   return 0;
}

const char *ctl_stick_name(int mode)
{
   return mode == CTL_STICK_MOVE ? "move" :
          mode == CTL_STICK_CUSTOM ? "custom" : "off";
}

int ctl_stick_parse(const char *s, int *out)
{
   const char *e;
   size_t n;
   if (!s || !out)
      return -1;
   while (*s == ' ' || *s == '\t')
      s++;
   e = s + strlen(s);
   while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' ||
                    e[-1] == '\n'))
      e--;
   n = (size_t)(e - s);
   if (name_eq(s, n, "OFF") || name_eq(s, n, "0"))
      *out = CTL_STICK_OFF;
   else if (name_eq(s, n, "MOVE") || name_eq(s, n, "1"))
      *out = CTL_STICK_MOVE;
   else if (name_eq(s, n, "CUSTOM") || name_eq(s, n, "2"))
      *out = CTL_STICK_CUSTOM;
   else
      return -1;
   return 0;
}

unsigned ctl_stick_bits(int mode, int lx, int ly, unsigned *state)
{
   unsigned st = state ? *state : 0, d = 0;
   int dx = lx - 128, dy = ly - 128;
   /* Engaged directions stay engaged down to the release threshold. */
   if (dx <= -(st & CTL_STICK_LEFT ? CTL_STICK_OFF_AT : CTL_STICK_ON))
      d |= CTL_STICK_LEFT;
   else if (dx >= (st & CTL_STICK_RIGHT ? CTL_STICK_OFF_AT : CTL_STICK_ON))
      d |= CTL_STICK_RIGHT;
   if (dy <= -(st & CTL_STICK_UP ? CTL_STICK_OFF_AT : CTL_STICK_ON))
      d |= CTL_STICK_UP;
   else if (dy >= (st & CTL_STICK_DOWN ? CTL_STICK_OFF_AT : CTL_STICK_ON))
      d |= CTL_STICK_DOWN;
   if (state)
      *state = d;
   if (mode == CTL_STICK_CUSTOM)
      return d;
   if (mode == CTL_STICK_MOVE)
      return (d & CTL_STICK_UP ? CTL_UP : 0) |
             (d & CTL_STICK_DOWN ? CTL_DOWN : 0) |
             (d & CTL_STICK_LEFT ? CTL_LEFT : 0) |
             (d & CTL_STICK_RIGHT ? CTL_RIGHT : 0);
   return 0;
}

unsigned ctl_pad_word(unsigned buttons, int mode, int lx, int ly,
                      unsigned *state)
{
   buttons &= ~CTL_STICK_ALL;
   if (mode == CTL_STICK_OFF)
   {
      if (state)
         *state = 0;
      return buttons;
   }
   return buttons | ctl_stick_bits(mode, lx, ly, state);
}

int ctl_stick_only(unsigned mask)
{
   mask &= CTL_ALL;
   return (mask & CTL_STICK_ALL) && !(mask & ~CTL_STICK_ALL);
}

const char *ctl_menu_name(int menu_home)
{
   return menu_home ? "home" : "start_select";
}

int ctl_menu_parse(const char *s, int *out)
{
   const char *e;
   size_t n;
   if (!s || !out)
      return -1;
   while (*s == ' ' || *s == '\t')
      s++;
   e = s + strlen(s);
   while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' ||
                    e[-1] == '\n'))
      e--;
   n = (size_t)(e - s);
   if (name_eq(s, n, "START_SELECT") || name_eq(s, n, "START+SELECT"))
      *out = CTL_MENU_START_SELECT;
   else if (name_eq(s, n, "HOME"))
      *out = CTL_MENU_HOME;
   else
      return -1;
   return 0;
}

int ctl_parse(const char *s, unsigned *out)
{
   unsigned mask = 0;
   const char *p = s;

   if (!s || !out)
      return -1;
   while (*p == ' ' || *p == '\t')
      p++;
   {
      /* NONE, alone, is the only way to say "unbound". */
      const char *e = p + strlen(p);
      while (e > p && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' ||
                       e[-1] == '\n'))
         e--;
      if (name_eq(p, (size_t)(e - p), "NONE"))
      {
         *out = 0;
         return 0;
      }
   }
   for (;;)
   {
      const char *t, *te;
      unsigned bit;
      while (*p == ' ' || *p == '\t')
         p++;
      t = p;
      while (*p && *p != '+' && *p != ' ' && *p != '\t' && *p != '\r' &&
             *p != '\n')
         p++;
      te = p;
      if (te == t)
         return -1;                     /* empty token: "", "L+", "+L"   */
      bit = button_bit(t, (size_t)(te - t));
      if (!bit || (mask & bit))
         return -1;                     /* unknown or repeated button     */
      mask |= bit;
      while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
         p++;
      if (!*p)
         break;
      if (*p != '+')
         return -1;                     /* junk between buttons           */
      p++;
   }
   *out = mask;
   return 0;
}

unsigned ctl_button_order(int i)
{
   return (i >= 0 && i < CTL_NBUTTONS) ? BUTTONS[i].bit : 0;
}

size_t ctl_format(unsigned mask, char *buf, size_t sz,
                  const char *const *names, const char *none)
{
   size_t o = 0;
   int i, first = 1;

   if (!buf || !sz)
      return 0;
   buf[0] = '\0';
   if (!(mask & CTL_ALL))
   {
      snprintf(buf, sz, "%s", none ? none : "NONE");
      return strlen(buf);
   }
   for (i = 0; i < CTL_NBUTTONS; i++)
   {
      int n;
      if (!(mask & BUTTONS[i].bit))
         continue;
      n = snprintf(buf + o, sz - o, "%s%s", first ? "" : "+",
                   names ? names[i] : BUTTONS[i].name);
      if (n < 0 || (size_t)n >= sz - o)
      {
         buf[sz - 1] = '\0';
         return strlen(buf);
      }
      o += (size_t)n;
      first = 0;
   }
   return o;
}

/* Does `a` take the input `mask`?  A game button's two buttons are
 * alternatives, never a chord: L or Square does not hold the chord L+SQUARE. */
static int takes(const ctl_map *m, int a, unsigned mask)
{
   if (a < CTL_GAME_COUNT)
      return ctl_popcount(mask) == 1 && (m->bind[a] & mask);
   return m->bind[a] == mask;
}

/* Take the input `mask` from `a`, which takes() it.  A game button keeps its
 * other button, as its first. */
static void lose(ctl_map *m, int a, unsigned mask)
{
   if (a < CTL_GAME_COUNT)
   {
      m->bind[a] = (uint16_t)(m->bind[a] & ~mask);
      m->alt[a] = 0;
   }
   else
      m->bind[a] = 0;
}

int ctl_find(const ctl_map *m, unsigned mask, int except)
{
   int a;
   if (!mask)
      return -1;
   for (a = 0; a < CTL_ACTIONS; a++)
      if (a != except && ctl_available(a) && takes(m, a, mask))
         return a;
   return -1;
}

/* The steal half of the conflict rule. */
static void steal(ctl_map *m, int a, unsigned mask, int *stolen)
{
   int j = ctl_find(m, mask, a);
   if (j >= 0)
      lose(m, j, mask);
   if (stolen)
      *stolen = j;
}

int ctl_assign(ctl_map *m, int a, unsigned mask, int *stolen)
{
   int err = ctl_check(a, mask);
   if (stolen)
      *stolen = -1;
   if (err != CTL_OK)
      return err;
   steal(m, a, mask, stolen);
   m->bind[a] = (uint16_t)mask;
   if (a < CTL_GAME_COUNT)
      m->alt[a] = 0;
   /* Any assignment to Video preset -- a binding, its default, a blank --
    * is not the player's "none": that is ctl_unbind().  (A Video preset
    * whose input is stolen was bound, so video_off was already 0: it goes
    * blank as AUTO.) */
   if (a == CTL_SC_VIDEO)
      m->video_off = 0;
   return CTL_OK;
}

int ctl_add(ctl_map *m, int a, unsigned mask, int *stolen)
{
   int err;
   if (stolen)
      *stolen = -1;
   if (a < 0 || a >= CTL_GAME_COUNT)
      return CTL_E_ACTION;
   err = ctl_check(a, mask);
   if (err != CTL_OK)
      return err;
   if (!m->bind[a])
      return ctl_assign(m, a, mask, stolen);
   if (!mask || (m->bind[a] & mask))
      return CTL_OK;
   steal(m, a, mask, stolen);
   m->bind[a] = (uint16_t)(ctl_primary(m, a) | mask);
   m->alt[a] = (uint16_t)mask;
   return CTL_OK;
}

int ctl_unbind(ctl_map *m, int a)
{
   int err = ctl_assign(m, a, 0, NULL);
#ifdef REWIND
   if (err == CTL_OK && a == CTL_SC_VIDEO)
      m->video_off = 1;
#endif
   return err;
}

/* `sec` holds each game button's second button; on entry the map itself holds
 * the first ones only (alt[] all 0), so they are settled exactly as a table
 * without seconds is. */
/* CONFIG.INI key of game button `a`'s second PSP button: `bind_*_2`.  Built,
 * not tabled: a pointer table would move .rodata (the layout lock). */
static void alt_key(char *key, size_t n, int a)
{
   snprintf(key, n, "%s_2", INFO[a].key);
}

static int repair_in(ctl_map *m, int legacy_swap, const uint16_t *sec,
                     void (*note)(void *user, int a, int winner), void *user)
{
   int a, b, changed = 0;

   /* The menu button is a two-valued switch; anything else is corruption,
    * and the safe answer is the mode that never needs a kernel module. */
   if (m->menu_home > CTL_MENU_HOME)
   {
      m->menu_home = CTL_MENU_START_SELECT;
      changed++;
   }
   /* Turbo behaviour: a rate we do not have, or a mode that is neither, is
    * corruption too; the defaults (15 a second, Hold) are the answer. */
   for (a = 0; a < CTL_TURBO_N; a++)
   {
      if (m->turbo_half[a] < CTL_TURBO_HALF_MIN ||
          m->turbo_half[a] > CTL_TURBO_HALF_MAX)
      {
         m->turbo_half[a] = CTL_TURBO_HALF_DEF;
         changed++;
      }
      if (m->turbo_toggle[a] > 1)
      {
         m->turbo_toggle[a] = 0;
         changed++;
      }
   }
   for (a = 0; a < CTL_ACTIONS; a++)
   {
      if (!ctl_available(a))
      {
         m->bind[a] = 0;
         continue;
      }
      if (ctl_check(a, m->bind[a]) != CTL_OK)
      {
         m->bind[a] = (uint16_t)load_default(a, legacy_swap);
         changed++;
         if (note)
            note(user, a, -1);
      }
   }
   /* Duplicates.  Walking in table order, the first holder of a contested
    * input finds the group; any earlier holder would already have settled it
    * and left a single owner behind. */
   for (a = 0; a < CTL_ACTIONS; a++)
   {
      unsigned mask = m->bind[a];
      int w = -1;
      if (!mask || ctl_find(m, mask, a) < 0)
         continue;
      for (b = 0; b < CTL_ACTIONS && w < 0; b++)
         if (ctl_available(b) && m->bind[b] == mask &&
             mask != load_default(b, legacy_swap))
            w = b;
      if (w < 0)
         w = a;
      for (b = 0; b < CTL_ACTIONS; b++)
         if (b != w && ctl_available(b) && m->bind[b] == mask)
         {
            m->bind[b] = 0;
            changed++;
            if (note)
               note(user, b, w);
         }
   }
   /* Second buttons, in table order.  One that is already taken is dropped,
    * unless the holder is a default nobody wrote down: then it is explicit
    * beats default again. */
   for (a = 0; a < CTL_GAME_COUNT; a++)
   {
      unsigned s = sec[a];
      int h;
      if (!s)
         continue;
      if (ctl_check(a, s) != CTL_OK)
      {
         changed++;
         if (note)
            note(user, CTL_ACTIONS + a, -1);
         continue;
      }
      h = ctl_find(m, s, -1);
      if (h == a)
      {
         changed++;               /* the same button twice is one button */
         continue;
      }
      if (h >= 0)
      {
         int untouched = !m->keep[h] &&
                         ctl_primary(m, h) == load_default(h, legacy_swap) &&
                         !(h < CTL_GAME_COUNT && (m->alt[h] & s));
         changed++;
         if (!untouched)
         {
            if (note)
               note(user, CTL_ACTIONS + a, h);
            continue;
         }
         lose(m, h, s);
         if (note)
            note(user, h, CTL_ACTIONS + a);
      }
      if (m->bind[a])
         m->alt[a] = (uint16_t)s;
      m->bind[a] = (uint16_t)(m->bind[a] | s);
   }
   /* Video preset's explicit none only means anything while it is unbound
    * (ctl_map.h); a bound row, or anything but 0/1, is AUTO. */
   if (m->video_off && (m->video_off > 1 || m->bind[CTL_SC_VIDEO]))
   {
      m->video_off = 0;
      changed++;
   }
#ifndef REWIND
   m->video_off = 0;
#endif
   return changed;
}

int ctl_repair(ctl_map *m,
               void (*note)(void *user, int a, int winner), void *user)
{
   uint16_t sec[CTL_GAME_COUNT];
   int a, bad = 0;
   for (a = 0; a < CTL_GAME_COUNT; a++)
   {
      unsigned s = m->alt[a];
      sec[a] = 0;
      if (!s)
         continue;
      if (ctl_popcount(s) == 1 && (m->bind[a] & s) == s &&
          ctl_popcount(m->bind[a]) == 2)
      {
         sec[a] = (uint16_t)s;
         m->bind[a] = (uint16_t)(m->bind[a] & ~s);
      }
      else
         bad++;               /* a second that is not part of its binding */
      m->alt[a] = 0;
   }
   return bad + repair_in(m, 0, sec, note, user);
}

static void repair_evt(void *user, int a, int winner)
{
   (void)user;
   FE_EVT_ONLY(a);
   FE_EVT_ONLY(winner);
   /* CTL_ACTIONS + i names game button i's second key, bind_*_2. */
   if (winner < 0)
      fe_evt("config_bind_invalid key=%s%s -> default",
             INFO[a % CTL_ACTIONS].key, a < CTL_ACTIONS ? "" : "_2");
   else
      fe_evt("config_bind_conflict key=%s%s lost_to=%s%s -> NONE",
             INFO[a % CTL_ACTIONS].key, a < CTL_ACTIONS ? "" : "_2",
             INFO[winner % CTL_ACTIONS].key,
             winner < CTL_ACTIONS ? "" : "_2");
}

CTL_COLD int ctl_load_ini(ctl_map *m, const char *path)
{
   int a, bad = 0, swap;
   char probe[96];
   uint16_t sec[CTL_GAME_COUNT] = { 0 };

   /* THE btn_swap MIGRATION.  3.0's Settings "A/B buttons" row stored
    * `btn_swap = 1` for Cross-is-A; the 3.1 candidates kept it as the base
    * a missing bind_a/bind_b resolved to.  The row is gone and the key has
    * no meaning of its own any more, so a config that still depends on it
    * (nonzero, and at least one of the two keys absent) is loaded exactly
    * the way those builds loaded it, and A and B are then marked keep: the
    * next save writes the effective pair, the Controls page shows it, and
    * the key is never consulted again.  With both keys present it is
    * ignored outright -- which is what makes pcfg_save's mirror of it
    * (ctl_legacy_swap) inert for this build. */
   swap = fe_ini_get_int(path, "btn_swap", 0) != 0 &&
          !(fe_ini_get(path, INFO[CTL_GAME_A].key, probe, sizeof(probe)) &&
            fe_ini_get(path, INFO[CTL_GAME_B].key, probe, sizeof(probe)));
   defaults_in(m, swap);
   for (a = 0; a < CTL_ACTIONS; a++)
   {
      char v[96];
      unsigned mask;
      int err;

      if (!ctl_available(a) || !fe_ini_get(path, INFO[a].key, v, sizeof(v)))
         continue;
      m->keep[a] = 1;      /* in the file: always rewritten from now on */
      if (strlen(v) >= sizeof(v) - 1)
         err = -1;         /* fe_ini_get truncated it: not a value we know */
      else if (a == CTL_SC_VIDEO && ctl_parse(v, &mask) != 0 &&
               ctl_word_eq(v, CTL_VIDEO_OFF_WORD))
      {
         /* The player's explicit none (ctl_map.video_off).  Plain NONE is
          * AUTO: files from before this word say it either way. */
         m->bind[a] = 0;
#ifdef REWIND
         m->video_off = 1;
#endif
         continue;
      }
      else if (ctl_parse(v, &mask) != 0)
         err = -1;
      else
         err = ctl_check(a, mask);
      if (err == CTL_OK)
      {
         m->bind[a] = (uint16_t)mask;
         continue;
      }
      bad++;
      FE_EVT_ONLY(err);
      fe_evt("config_bind_invalid key=%s value=\"%s\" reason=%s -> default",
             INFO[a].key, v, err < 0 ? "unparseable" : ctl_error_text(err));
   }
   /* Second buttons.  Absent, NONE or unusable all mean none: there is no
    * default to fall back to. */
   for (a = 0; a < CTL_GAME_COUNT; a++)
   {
      char key[24], v[96];
      unsigned mask;
      alt_key(key, sizeof(key), a);
      if (!fe_ini_get(path, key, v, sizeof(v)))
         continue;
      m->alt_keep[a] = 1;
      if (strlen(v) < sizeof(v) - 1 && ctl_parse(v, &mask) == 0 &&
          ctl_check(a, mask) == CTL_OK)
         sec[a] = (uint16_t)mask;
      else
      {
         bad++;
         fe_evt("config_bind_invalid key=%s value=\"%s\" reason=unusable"
                " -> NONE", key, v);
      }
   }
   /* The menu button.  A value we do not know falls back to the default --
    * START+SELECT, which always works -- and is reported like a bad binding;
    * the key stays "in the file" so the next save rewrites it sanely. */
   {
      char v[32];
      int mh;
      if (fe_ini_get(path, CTL_MENU_KEY, v, sizeof(v)))
      {
         m->menu_keep = 1;
         if (strlen(v) < sizeof(v) - 1 && ctl_menu_parse(v, &mh) == 0)
            m->menu_home = (uint8_t)mh;
         else
         {
            bad++;
            fe_evt("config_bind_invalid key=%s value=\"%s\" reason=unparseable"
                   " -> default", CTL_MENU_KEY, v);
         }
      }
   }
   /* Turbo behaviour.  Same rules as every key here: absent = the default
    * and nothing is written back; a value we do not know = the default,
    * reported, and the key stays "in the file" so the next save repairs
    * it. */
   for (a = 0; a < CTL_TURBO_N; a++)
   {
      int k;
      for (k = 0; k < 2; k++)
      {
         char v[32];
         int x = 0, ok;
         if (!fe_ini_get(path, TURBO_KEYS[a][k], v, sizeof(v)))
            continue;
         ok = strlen(v) < sizeof(v) - 1 &&
              (k ? ctl_turbo_mode_parse(v, &x)
                 : ctl_turbo_rate_parse(v, &x)) == 0;
         if (k)
            m->turbo_mode_keep[a] = 1;
         else
            m->turbo_rate_keep[a] = 1;
         if (!ok)
         {
            bad++;
            fe_evt("config_bind_invalid key=%s value=\"%s\" reason=unparseable"
                   " -> default", TURBO_KEYS[a][k], v);
         }
         else if (k)
            m->turbo_toggle[a] = (uint8_t)x;
         else
            m->turbo_half[a] = (uint8_t)x;
      }
   }
   repair_in(m, swap, sec, repair_evt, NULL);
   if (swap)
   {
      char fa[24], fb[24];
      m->keep[CTL_GAME_A] = 1;
      m->keep[CTL_GAME_B] = 1;
      ctl_format(ctl_primary(m, CTL_GAME_A), fa, sizeof(fa), NULL, NULL);
      ctl_format(ctl_primary(m, CTL_GAME_B), fb, sizeof(fb), NULL, NULL);
      fe_evt("config_migrate key=btn_swap -> bind_a=%s bind_b=%s", fa, fb);
   }
   return bad;
}

int ctl_legacy_swap(const ctl_map *m)
{
   /* First buttons: a 3.0 build reads no second ones. */
   return ctl_primary(m, CTL_GAME_A) == CTL_CROSS &&
          ctl_primary(m, CTL_GAME_B) == CTL_CIRCLE;
}

CTL_COLD int ctl_save_ini(ctl_map *m, const char *path)
{
   int a, rc = 0;
   for (a = 0; a < CTL_ACTIONS; a++)
   {
      char v[64];
      if (!ctl_available(a))
         continue;
      if (a == CTL_SC_VIDEO && m->video_off && !m->bind[a])
         snprintf(v, sizeof(v), "%s", CTL_VIDEO_OFF_WORD);
      else if (!m->keep[a] && ctl_primary(m, a) == ctl_default(a))
         continue;
      else
         ctl_format(ctl_primary(m, a), v, sizeof(v), NULL, NULL);
      if (fe_ini_set(path, INFO[a].key, v) != 0)
         rc = -1;
      else
         m->keep[a] = 1;
   }
   for (a = 0; a < CTL_GAME_COUNT; a++)
   {
      char key[24], v[16];
      if (!m->alt_keep[a] && !m->alt[a])
         continue;
      alt_key(key, sizeof(key), a);
      ctl_format(m->alt[a], v, sizeof(v), NULL, NULL);
      if (fe_ini_set(path, key, v) != 0)
         rc = -1;
      else
         m->alt_keep[a] = 1;
   }
   if (m->menu_keep || m->menu_home != CTL_MENU_START_SELECT)
   {
      if (fe_ini_set(path, CTL_MENU_KEY, ctl_menu_name(m->menu_home)) != 0)
         rc = -1;
      else
         m->menu_keep = 1;
   }
   for (a = 0; a < CTL_TURBO_N; a++)
   {
      if (m->turbo_rate_keep[a] || m->turbo_half[a] != CTL_TURBO_HALF_DEF)
      {
         if (fe_ini_set_int(path, TURBO_KEYS[a][0],
                            ctl_turbo_rate(m->turbo_half[a])) != 0)
            rc = -1;
         else
            m->turbo_rate_keep[a] = 1;
      }
      if (m->turbo_mode_keep[a] || m->turbo_toggle[a])
      {
         if (fe_ini_set(path, TURBO_KEYS[a][1],
                        ctl_turbo_mode_name(m->turbo_toggle[a])) != 0)
            rc = -1;
         else
            m->turbo_mode_keep[a] = 1;
      }
   }
   return rc;
}

uint32_t ctl_game_mask(const ctl_map *m, unsigned pad)
{
   uint32_t r = 0;
   int i;
   for (i = 0; i < CTL_GAME_COUNT; i++)
      if (pad & m->bind[i])
         r |= 1u << INFO[i].retro_id;
   return r;
}

unsigned ctl_chord_free(const ctl_map *m, unsigned pad, uint16_t *held)
{
   unsigned h = *held & pad, b;          /* a released button is the game's */
   int a;
   if (!m->menu_home && (pad & CTL_MENU_CHORD) == CTL_MENU_CHORD)
      h |= CTL_MENU_CHORD;
   for (a = CTL_SC_FF; a < CTL_SC_END; a++)
   {
      b = m->bind[a];
      if ((b & (b - 1)) && (pad & b) == b)    /* a chord, wholly held */
         h |= b;
   }
   *held = (uint16_t)h;
   return pad & ~h;
}

uint32_t ctl_game_input(ctl_map *m, unsigned pad)
{
   return ctl_game_mask(m, ctl_chord_free(m, pad, &m->chord));
}

unsigned ctl_shortcuts(const ctl_map *m, unsigned pad, unsigned pad_new)
{
   unsigned f = 0, b;

   b = m->bind[CTL_SC_FF];
   if (!ctl_yields(m, CTL_SC_FF, pad))
   {
      if (ctl_held(pad, b))
         f |= CTL_FIRE_FF_HELD;
      if (ctl_edge(pad, pad_new, b))
         f |= CTL_FIRE_FF_PRESS;
   }
   /* Every action asks ctl_yields(), so CTL_F_YIELD in the table is the one
    * place the longer-chord rule is switched; Video preset has it off (see
    * the table comment). */
   if (ctl_edge(pad, pad_new, m->bind[CTL_SC_VIDEO]) &&
       !ctl_yields(m, CTL_SC_VIDEO, pad))
      f |= CTL_FIRE_VIDEO;
   if (ctl_trigger(pad, pad_new, m->bind[CTL_SC_SAVE]) &&
       !ctl_yields(m, CTL_SC_SAVE, pad))
      f |= CTL_FIRE_SAVE;
   else if (ctl_trigger(pad, pad_new, m->bind[CTL_SC_LOAD]) &&
            !ctl_yields(m, CTL_SC_LOAD, pad))
      f |= CTL_FIRE_LOAD;
   /* The START guard keeps the screenshot off the fixed START+SELECT chord
    * whatever it is bound to (ADR-0069). */
   b = m->bind[CTL_SC_SHOT];
   if (ctl_edge(pad, pad_new, b) && !(pad & CTL_START & ~b) &&
       !ctl_yields(m, CTL_SC_SHOT, pad))
      f |= CTL_FIRE_SHOT;
   if (ctl_trigger(pad, pad_new, m->bind[CTL_SC_PAUSE]) &&
       !ctl_yields(m, CTL_SC_PAUSE, pad))
      f |= CTL_FIRE_PAUSE;
   if (ctl_available(CTL_SC_CATCH) && ctl_held(pad, m->bind[CTL_SC_CATCH]) &&
       !ctl_yields(m, CTL_SC_CATCH, pad))
      f |= CTL_FIRE_CATCH;
#ifdef REWIND
   b = m->bind[CTL_SC_REWIND];
   if (!ctl_yields(m, CTL_SC_REWIND, pad))
   {
      if (ctl_held(pad, b))
         f |= CTL_FIRE_REWIND;
      if (ctl_edge(pad, pad_new, b))
         f |= CTL_FIRE_REWIND_PRESS;
   }
#endif
   return f;
}

int ctl_yields(const ctl_map *m, int a, unsigned pad)
{
   unsigned ma;
   int s;
   if (!ctl_available(a) || !(INFO[a].flags & CTL_F_YIELD))
      return 0;
   ma = m->bind[a];
   if (!ma)
      return 0;
   /* Shortcuts only (CTL_SC_END): a turbo button is one input and can never
    * strictly contain a chord, so the scan is the one it always was. */
   for (s = CTL_GAME_COUNT; s < CTL_SC_END; s++)
   {
      unsigned ms = m->bind[s];
      if (s == a || !ms || ms == ma || !ctl_available(s))
         continue;
      if ((ms & ma) == ma && (pad & ms) == ms)
         return 1;
   }
   return 0;
}

/* ---- turbo buttons (ctl_map.h) -------------------------------------------- */

int ctl_turbo_rate(int half)
{
   return half == 1 ? 30 : half == 3 ? 10 : 15;
}

int ctl_turbo_half_step(int half, int dir)
{
   /* 10 -> 15 -> 30 -> 10 is half 3 -> 2 -> 1 -> 3. */
   if (dir < 0)
      return half >= CTL_TURBO_HALF_MAX ? CTL_TURBO_HALF_MIN : half + 1;
   return half <= CTL_TURBO_HALF_MIN ? CTL_TURBO_HALF_MAX : half - 1;
}

/* Skips leading blanks; returns the length without trailing blanks. */
static size_t trimmed(const char **s)
{
   const char *e;
   while (**s == ' ' || **s == '\t')
      (*s)++;
   e = *s + strlen(*s);
   while (e > *s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' ||
                     e[-1] == '\n'))
      e--;
   return (size_t)(e - *s);
}

int ctl_turbo_rate_parse(const char *s, int *half)
{
   size_t n;
   if (!s || !half)
      return -1;
   n = trimmed(&s);
   if (name_eq(s, n, "30"))
      *half = 1;
   else if (name_eq(s, n, "15"))
      *half = 2;
   else if (name_eq(s, n, "10"))
      *half = 3;
   else
      return -1;
   return 0;
}

const char *ctl_turbo_mode_name(int toggle)
{
   return toggle ? "toggle" : "hold";
}

int ctl_turbo_mode_parse(const char *s, int *toggle)
{
   size_t n;
   if (!s || !toggle)
      return -1;
   n = trimmed(&s);
   if (name_eq(s, n, "HOLD"))
      *toggle = 0;
   else if (name_eq(s, n, "TOGGLE"))
      *toggle = 1;
   else
      return -1;
   return 0;
}

const char *ctl_turbo_key(int a, int which)
{
   if (a < CTL_TURBO_FIRST || a >= CTL_TURBO_FIRST + CTL_TURBO_N ||
       which < 0 || which > 1)
      return NULL;
   return TURBO_KEYS[a - CTL_TURBO_FIRST][which];
}

void ctl_turbo_stop(ctl_turbo *t)
{
   int i;
   for (i = 0; i < CTL_TURBO_N; i++)
      t->run[i] = 0;
   t->live = 0;
}

void ctl_turbo_pad(const ctl_map *m, ctl_turbo *t, unsigned pad,
                   unsigned pad_new, uint32_t frame, int enabled)
{
   unsigned live = 0;
   int i;
   for (i = 0; i < CTL_TURBO_N; i++)
   {
      unsigned b = m->bind[CTL_TURBO_FIRST + i];
      if (!b || !enabled)
         t->run[i] = 0;
      else if (m->turbo_toggle[i])
      {
         /* Toggle: each press flips it; a train begins on its press. */
         if (pad_new & b)
         {
            t->run[i] = (uint8_t)!t->run[i];
            t->t0[i] = frame;
         }
      }
      else if (!(pad & b))
         t->run[i] = 0;
      else if (!t->run[i])
      {
         /* Hold: the train begins on the frame the button is first seen
          * down, so its first frame is always a press. */
         t->run[i] = 1;
         t->t0[i] = frame;
      }
      live |= t->run[i];
   }
   t->live = (uint8_t)live;
}

uint32_t ctl_turbo_mask(const ctl_map *m, const ctl_turbo *t, uint32_t frame)
{
   uint32_t r = 0;
   int i;
   for (i = 0; i < CTL_TURBO_N; i++)
   {
      unsigned half = m->turbo_half[i];
      if (!t->run[i])
         continue;
      if (half < CTL_TURBO_HALF_MIN || half > CTL_TURBO_HALF_MAX)
         half = CTL_TURBO_HALF_DEF;
      /* `half` frames on, `half` off, from the train's first frame. */
      if ((((frame - t->t0[i]) / half) & 1u) == 0)
         r |= 1u << INFO[CTL_TURBO_FIRST + i].retro_id;
   }
   return r;
}
