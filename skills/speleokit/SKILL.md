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
4. Choose the cross sections: run `speleokit cuts P.wpj`, read **every** note yourself, take the stations whose notes ask for a section, then those that
   show something (a formation, a big rock, a ledge, water, a hall, a narrow place, a change of shape), about one for each distinct part. Say why each was chosen.
5. `speleokit map P.wpj sheet.pdf --format plain|framed|FILE.sheet --lang tr --cuts LIST ...`, also `.svg` and `.png`. A long cave gets an overview and detail
   sheets: `--detail 1:500`. Look at the picture next to the notebook page, whole and cropped at full resolution.
6. On request: `model P.wpj cave.html`, `export P.wpj kml cave.kml`.
7. Another look or a new template: copy `templates/example.sheet` next to the project, edit it, render (see AGENTS.md).
8. What the user tells you (entrance, coordinates, what a word means, size of a formation, who drew it) is stored with
   `speleokit fact`, then the outputs are made again with `--force`.

## Look before you hand it over

- **Sheet**: is the passage white between two thin walls, or a black line? Does a sign, a name or a leader line cover something? If so: larger scale, larger
  paper or detail sheets.
- **Cross sections**: do they show what the notes say is there? Is their place assumed? Then tell the user or ask.
- **3D model**: people stood at every station, so there is ground under each. `stations_with_ground_over_1_m_off` and `shots_through_rock` are 0. No rods, no
  stone floating in the air, no passage that could not exist in nature. Very high U or up shots at neighbouring stations are one high gallery; a low station
  between them is a way under a rock. The output lists ledges, chimneys and galleries it had to guess: read them against the notes, ask the user about the
  doubtful ones, and store "measured from the rope" with `fact P.wpj "station NAME" hanging`.

## Never

- Invent coordinates, names, dates, survey grade or archive number. Ask.
- Change readings to make a drawing look better, or overwrite notebook-derived files without saying so.
- Share or upload a file that gives a cave's location away (KML, X/Y on a sheet) without asking.
- Present estimated walls, cross sections or invented formations as measured.
