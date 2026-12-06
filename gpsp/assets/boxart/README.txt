GBAdhoc box art -- the small cover shown beside each game in the Shelf layout.

WHERE.  Put one picture per game in this folder (boxart/, next to EBOOT.PBP),
named EXACTLY like the ROM, with the picture's extension instead of .gba /
.gb / .gbc:

    roms/Pokemon - Emerald Version (USA, Europe).gba
    boxart/Pokemon - Emerald Version (USA, Europe).png     <- found
    boxart/Pokemon Emerald.png                             <- silently ignored

The name is the only thing that matches a picture to a game.  There is no
database and no fuzzy matching, and a wrong name shows no error: the game
just has no cover.  If a cover is missing, check the name first.  A ROM in a
subfolder of roms/ still has its picture loose in boxart/ (no subfolders).

FORMATS.  .png, .jpg / .jpeg or .bmp, any size.  Bigger is better: covers are
scaled down smoothly, so a large scan looks sharper than a small one.  A
portrait cover (about 5:7) fills the card; other shapes are fitted inside it.

THE .565 FILES.  The first time a cover is shown, GBAdhoc saves a ready-to-
draw copy beside it with the extension .565, so it loads instantly next time.
That is normal; leave them.  Delete one to make it re-read your picture.

NO HERO ART?  Marquee uses the cover as the backdrop for any game that has no
picture in hero/.

WHERE TO GET COVERS.  Any cover scan you have the right to use.  The
libretro-thumbnails project's "Named_Boxarts" folders for Game Boy Advance,
Game Boy and Game Boy Color already use the No-Intro names most ROM sets
use, so they usually match without renaming:

    https://github.com/libretro-thumbnails

The GBAdhoc art repository has ready-made packs and a tool that renames a pack
to match the ROMs you actually have:

    https://github.com/ShoshinFauteux/GBAdhoc-heroart
