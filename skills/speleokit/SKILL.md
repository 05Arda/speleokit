---
name: speleokit
description: Turn cave survey notes into maps, 3D models and Google Earth files with the speleokit command. Use for cave surveys and cave mapping, in any language, notebook photos with From/To, azimuth, clino and LRUD readings, Walls projects (.wpj, .srv), cave map sheets (template sheets, new templates on request), cross sections, cave formations on a map, or placing a cave on Google Earth.
---

# speleokit

`speleokit COMMAND PROJECT.wpj ...` (`speleokit help COMMAND`; `--json` to parse; `--encoding cp1254` for Turkish projects).

**Read the full guide before the first command**: `AGENTS.md` two folders above the real location of this file
(`readlink -f` it; usually the speleokit repository). It has the sketch file, both sheet templates, the outputs and the checklist.

## The job

1. Look in the project folder first: `speleokit tree P.wpj`, `speleokit facts P.wpj`, and any script or note there (a `yenile.sh` rebuilds all).
2. New data: copy the notebook table exactly into CSV, `?` after doubtful readings; `speleokit enter` previews, `--write` saves.
3. `speleokit check P.wpj`, then trace the sketch into a sketch file.
4. `speleokit map P.wpj sheet.pdf --format plain|framed|FILE.sheet --lang tr ...`, also `.svg` and `.png`; look at the picture next to the notebook page.
5. On request: `model P.wpj cave.html`, `export P.wpj kml cave.kml`.
6. Another look or a new template: copy `templates/example.sheet` next to the project, edit it, render (see AGENTS.md).
7. What the user tells you (entrance, coordinates, what a word means, size of a formation, who drew it) is stored with
   `speleokit fact`, then the outputs are made again with `--force`.

## Never

- Invent coordinates, names, dates, survey grade or archive number. Ask.
- Change readings to make a drawing look better, or overwrite notebook-derived files without saying so.
- Share or upload a file that gives a cave's location away (KML, X/Y on a sheet) without asking.
- Present estimated walls, cross sections or invented formations as measured.
