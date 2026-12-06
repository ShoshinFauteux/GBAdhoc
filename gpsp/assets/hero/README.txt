GBAdhoc hero art -- the full-screen backdrop behind each game in the Marquee
layout.

WHERE.  Put one picture per game in this folder (hero/, next to EBOOT.PBP),
named EXACTLY like the ROM, with the picture's extension instead of .gba /
.gb / .gbc:

    roms/Pokemon - LeafGreen Version (USA).gba
    hero/Pokemon - LeafGreen Version (USA).png     <- found
    hero/Pokemon LeafGreen.png                     <- silently ignored

The name is the only thing that matches a picture to a game.  There is no
database and no fuzzy matching, and a wrong name shows no error: the game
just has no backdrop.  If one is missing, check the name first.  A ROM in a
subfolder of roms/ still has its picture loose in hero/ (no subfolders).

FORMATS.  .png, .jpg / .jpeg or .bmp.  Make it widescreen: 480x272 is the
PSP screen exactly; any 16:9 picture works and is fitted to the screen.

THE .565 FILES.  The first time a backdrop is shown, GBAdhoc saves a ready-to-
draw copy beside it with the extension .565, so it loads instantly next time.
That is normal; leave them.  Delete one to make it re-read your picture.
Packs from the art repository ship these already made.

NO HERO ART?  Marquee falls back to the game's cover from boxart/, and to a
plain card if there is no cover either.  Both kinds of art are optional.

WHERE TO GET IT.  Ready-made packs, a tool that renames a pack to match the
ROMs you actually have, the prompt used to generate the existing set, and a
script that makes a backdrop from box art are all in the GBAdhoc art repo:

    https://github.com/ShoshinFauteux/GBAdhoc-heroart

The packs are generated images, not scans or official artwork.
