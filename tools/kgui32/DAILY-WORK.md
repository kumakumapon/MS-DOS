# Daily work in KGUI32

## Editor

Ctrl+D saves a new plain text generation in Work. Ctrl+Shift+D toggles
automatic snapshots of changed documents at 60 second intervals for this
Editor process. They start disabled. Keep the HDD when restarting.

Open the original document, then press Ctrl+Q. Use the arrows to browse
KGD0000.TXT through KGD0099.TXT. These slots are shared across documents.
Check the file name, byte counts and the first difference before restoring.
Restore replaces the buffer in one undoable step. Save As opens the picker
after restoring the buffer. Neither action silently writes the original.
Keep current cancels the comparison. Discard unwanted snapshots explicitly
with Files → Delete, which moves them to Trash. Automatic saving stops on
failure or exhaustion. A Work export can include private drafts.

## Files

From the Work manager press Ctrl+F. Search the path and file contents with
an ASCII substring, or press Enter on an empty query to list files. Content
search covers files up to 64 KiB. The scan visits up to 32 directories and
shows up to 192 matches, indicating partial results. Enter opens the folder.
Space marks files and C copies marked items into Work/COLLECT without
overwriting collisions. A cancelled batch keeps finished copies. The
manager remembers explicit view and sort choices for up to 16 folders per
session. Files copied while changing should be checked before use.

## Applications

- [CSV Viewer](APP-REGISTRY.md) exports new CSV generations. Quoted line
  breaks become spaces and rows use CRLF. Input is Shift-JIS.
- Quick Notes stores ten 40-byte notes. Next cycles them. Ctrl+V pastes
  Japanese text copied from Editor. Find looks for clipboard text.
  Auto enables saving after ten idle seconds.
- Calendar uses E for a day in the displayed month. Type the day and press
  Enter. Enter saves a short appointment in YYYYMMDD.TXT in Work.
  Opening Calendar or choosing Today shows today's entry. Esc dismisses it.
  These names are shared with Work, so check existing text before saving.
- Image uses P to enable painting. Keys 1–5 select freehand, line, rectangle,
  flood fill and an alphanumeric stamp from the clipboard. U undoes a stroke.
