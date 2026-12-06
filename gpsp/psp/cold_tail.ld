/* cold_tail.ld -- the cold tail, added to psp-gcc's default script with
 * INSERT (psp/Makefile, every build).
 *
 * Code in .text.me_wmap_cold (gba_memory.h ME_WMAP_COLD) is linked after all
 * other text, in an output section of its own, so adding or growing it moves
 * no pinned function (docs/LAYOUT-PINNING.md): only what follows .text, which
 * `pin ro` places.  It holds the ME write maps' DMA note and row diff,
 * which run only for a game that writes the palette or OAM by DMA or while
 * lines draw.  GBA_LINK's instance B keeps its copies in its own text (the
 * CORE pin, in front of instance A's cold text, absorbs those bytes):
 * here they would push .rodata, and so .data, past its 8 KiB page.
 * .text.fe_cold (ctl_map.c CTL_COLD) is frontend code that runs at boot and
 * from menus only, kept out of its group so that it moves no pin;
 * .text.fe_cold_ro holds such code's constants (GCC lets a section hold
 * code or data, not both). */
SECTIONS
{
  .text.cold_tail :
  {
    EXCLUDE_FILE(*gbalink_core_b.o) *(.text.me_wmap_cold)
    *(.text.fe_cold)
    *(.text.fe_cold_ro)
  }
}
INSERT AFTER .text;

/* .text.fe_cold2 (and its constants): cold code linked AFTER the syscall
 * stubs (.sceStub.text), which per-frame code calls: code added here, unlike
 * in the cold tail above, moves no stub (docs/LAYOUT-PINNING.md section 10,
 * "Cold code that moves nothing").  It spends the gap before `pin ro` all the same. */
SECTIONS
{
  .text.cold_tail2 :
  {
    *(.text.fe_cold2)
    *(.text.fe_cold2_ro)
  }
}
INSERT AFTER .sceStub.text;
