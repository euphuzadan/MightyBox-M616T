# Moving network game saves

> **MightyBox RC5 is a [source preview](preview.md).** Review the migration on an offline copy. Keep your original saves and current installation intact.

Network games now save under `games/network-saves/<SHA-256 of the ROM>/<original filename>.<suffix>`.
Different ROMs with the same filename get separate folders. Identical copies with the
same name share progress across SMB and HTTPS. Local and USB games still use `games/saves`.

Older flat network saves contain no ROM fingerprint. The box leaves those files alone.
Only migrate when you know which original ROM produced the saves, including its exact
filename and revision. If unsure, keep the backup and start fresh.

1. Stop the game and back up the entire `network-saves` folder before first launch
   on the new build. Work on a separate offline copy using Python 3.
2. Preview one game from the project root.

   ```sh
   python tools/migrate-network-saves.py "work/network-saves" "roms/Quest.nes"
   ```

3. Check the listed files. Repeat with `--apply` to copy the matching `.state`,
   `.sav`, `.slot1` and `.slot2` files into a new folder. The tool keeps the
   originals and refuses to merge with any existing destination.
4. With games still stopped, copy only the new digest folder into the box's
   `/tmp/sda1/freetvbox/games/network-saves/` if that folder is absent there.
   Never overwrite newer progress. Check the game resumes before retiring a backup.

Renaming a ROM changes the save filename. Keep the original name when migrating.
The tool cannot verify the provenance of an old save or emulator state compatibility.
