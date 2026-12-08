![Stitched with three sample clips](screenshot.png)

# Stitched

Turn a folder of videos into a 1080p, 30 fps MP4 timelapse. Select the folder, review the clips in filename order, set the playback speed, and select **Export MP4**. The default is 10×. Portrait and landscape clips retain their aspect ratios with black padding as needed.


Exports appear in the selected folder's `timelapse-exports` subfolder. Repeat exports receive a new filename. Stitched reads supported videos directly inside the selected folder.

| Shortcut | Action |
| --- | --- |
| Ctrl+O | Browse for input |
| Space | Export the active tab |
| ? | Show shortcuts |
| Q | Quit |

## Split a video

Open **Split Video**, choose a video file, set the clip length in minutes, and select **Split Video**. Numbered MP4s go in a new `split-clips` folder beside the source video. The clips keep the first audio track when present, and any remainder becomes a shorter final clip.

## Add music

Open **Add Music**, browse for a video and a music file, and select **Add Music**. The app replaces the audio and saves a separate MP4 beside the video. Short tracks loop, and long tracks end with the video.

## Command line

```sh
stitched export ./clips --speed 10 --json
stitched export ./clips --speed 10 --music ./track.mp3
stitched export ./clips --speed 20 --output ./timelapse.mp4
stitched split ./long-video.mp4 --minutes 1 --json
stitched music ./video.mp4 --music ./track.mp3 --json
stitched skill install
```

## Build and install on Omarchy

`bin/build` builds the Qt Quick app. `bin/test` runs the offscreen integration tests. `bin/install` builds and installs the Arch package.
