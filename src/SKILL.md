---
name: stitched
description: Make a timelapse or split a video into shorter MP4 clips with Stitched.
---

Run `stitched export FOLDER --speed 10 --json`. Pass `--music FILE` to add an optional soundtrack that loops or trims to fit. Clips are sorted by filename with numeric ordering. The result is saved in the folder's timelapse-exports subdirectory. Pass `--output FILE.mp4` to set an explicit destination. Its parent must exist. Stitched refuses to overwrite files. Read the JSON output for the exported path and stderr for errors.

Run `stitched split VIDEO --minutes 1 --json` to save numbered MP4s in a new split-clips folder beside the input file. The final clip can be shorter.

Run `stitched music VIDEO --music TRACK --json` to replace the audio on an existing video and save a new MP4 beside it.
