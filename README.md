# PencilPad

[![test](https://github.com/tohraan/pencilpad/actions/workflows/test.yml/badge.svg)](https://github.com/tohraan/pencilpad/actions/workflows/test.yml)

Write and draw with an Apple Pencil on a bare MacBook trackpad. No iPad, no extra hardware, no changes to the Mac.

The trackpad does not see an Apple Pencil as a touch. It does feel the push. PencilPad reads where that push is centred, subtracts the push of a finger resting in a bottom corner, and what is left is the Pencil.

> **Status: experimental.** It works for rough notes, marking things up and whiteboards. It does not feel like an iPad. Please read [Limits](#limits) first.

## What it does

| Mode | What happens | Good for |
|---|---|---|
| **Mark** (default) | Ink floats above whatever is open until you clear it | Web pages, PDFs, slides, video |
| **Draw** | Each stroke is sent to the app as a pen stroke with pressure, so it becomes the app's own ink | Whiteboards and drawing apps |
| **Type** | Letters are read and typed as text, after you train it on your own handwriting | Any text box |

Mark is the default because an app that does not expect a pen treats a stroke as a mouse drag. PencilPad remembers the mode for each app.

## Requirements

- A MacBook with a Force Touch trackpad, and Xcode command line tools (`xcode-select --install`)
- An Apple Pencil, or another stylus with a firm tip
- For Type only: Python 3 with numpy

Built and tested only on a MacBook Air (M4) with macOS 26.3. Reports from other Macs are very welcome.

## Install

```sh
git clone https://github.com/tohraan/pencilpad.git
cd pencilpad
./build.sh
open PencilPad.app
```

Allow PencilPad in **System Settings > Privacy & Security > Accessibility** when asked. It needs this to hold the pointer still while you write, and to send strokes and letters to other apps.

Without an Apple Development certificate the app is signed ad hoc, and macOS may ask for that permission again after each build.

## Use

1. Press **Control-Option-P** to switch on.
2. Point at the place you want to write, using the trackpad as usual.
3. Rest a finger in a bottom corner and press fairly firmly. A box the size of the real trackpad appears, and the light turns green. It stays there until you switch off; to move it, lift the finger, point somewhere else, rest the finger again and press B.
4. Write with the Pencil.
5. Lift the finger. The trackpad is normal again, and the ink stays.

These keys work only while the finger is resting:

| Key | Action | Key | Action |
|---|---|---|---|
| M / D / T | Mark, Draw, Type | Z | Undo |
| P | Pen | X, twice | Clear all ink |
| H | Highlighter | C | Copy ink as a picture |
| E | Eraser | F | Life-size box or whole screen |
| 1 to 5 | Colour | W | White page behind the ink |
| B | Move the box to the pointer | | |

PencilPad turns the trackpad's click off while you write and back on afterwards. If the app is killed by force, a small helper puts the click back within a second. If the click ever stays off, run `./PencilPad --clickon`.

## Teach it your handwriting (Type mode)

There is no ready-made reader in this repository, because the only one that exists was trained on one person's private handwriting. Training your own takes about 10 minutes of writing.

```sh
python3 -m pip install numpy
./PencilPad --learn            # session 1: 88 letters and words, about 5 minutes
./PencilPad --learn            # session 2
train/prepare.sh 1 2           # also downloads the English word list
cd train
python3 loop.py "first try" ses=1,2    # optional, slow: how well does it read writing it never saw?
python3 export.py 1,2
cd .. && ./build.sh
```

Quit PencilPad before building again. Recordings, models and everything made from them stay on your Mac and are ignored by git.

## How well it works

One writer, one Mac. The reader was scored only on writing it had never been trained on.

| | Result |
|---|---|
| Single letters, first guess | 143 of 151 (95%) |
| Single letters, right one in the top three | 99% |
| Whole words, first guess | about 14 of 20 |
| Start of a traced stroke, distance from the target (0.1.0) | 5.5 mm on average, 3.1 mm median |
| End of a traced stroke, distance from the target (0.1.0) | 2.2 mm median |

The goal is 99% for letters and words. It is not there yet. Some settings were chosen using the same writing, so expect somewhat lower scores on new writing. Every experiment, including the ones that failed, is in [EXPERIMENTS.md](EXPERIMENTS.md).

Draw mode was checked in Excalidraw and tldraw by playing back a recording.

## Limits

- **A finger must rest in a corner.** Without it the trackpad soon stops reporting the Pencil. There is an early experiment without a finger, for short, firm strokes: `NOFINGER=1 ./PencilPad`. It is not dependable and not in the app yet; see [docs/no-finger-mode.md](docs/no-finger-mode.md).
- **The first touch is blind.** The trackpad cannot sense the Pencil before it presses.
- **While PencilPad is on, only quick clicks work in the two bottom corners.** A press held longer than about 0.12 s counts as a finger resting to write. Click anywhere else as usual.
- **Your writing hand must stay off the trackpad.** Its push would be mixed into the Pencil's.
- **Type reads small letters a to z only.** No capitals, digits or punctuation.
- **Marks do not scroll** with the page under them.
- **Tried on one trackpad size only** (143 x 85 mm). The app asks the trackpad for its size, but nobody has checked another MacBook model yet ([#3](https://github.com/tohraan/pencilpad/issues/3)).
- **It relies on a private Apple framework** (`MultitouchSupport`), so a macOS update can break it, and it cannot go on the App Store.

## How it is built

| File | What is in it |
|---|---|
| `PencilPad.m` | Reading the trackpad, separating finger from Pencil, cleaning strokes, command line tools |
| `Ink.h` | Ink layer, tools, toolbar, sending strokes to apps |
| `Smooth.h` | Smoothing of the ink, the same for the stroke being drawn and the finished one |
| `NoFinger.h`, `Alone2.h` | Experiment: writing with no finger down, and the recording that tests it |
| `AppTest.h` | Checks of the app that need no trackpad |
| `eval/` | Scores ink on simulated strokes and on your own recordings (`eval/run.sh`) |
| `Type.h` | The app, shortcuts, typing |
| `Reader.h` | Handwriting reader that runs in the app, offline |
| `Learn.h`, `Trace.h` | Practice sessions and the traced accuracy test |
| `Film.m` | Optional camera recording for debugging (`--film`) |
| `train/` | Training, in plain numpy |

`./test.sh` runs every check that needs no trackpad and no recordings.

## Privacy

Nothing you write leaves your Mac, and PencilPad makes no network connections. The only download is the word list that `train/prepare.sh` fetches. `--learn`, `--words`, `--trace`, `--film` (camera) and the plain `./PencilPad` tool save recordings in the project folder. The app saves the words you correct, and your marks (the newest 1,000 for each app), so they are still there after a restart. Both stay in `~/Library/Application Support/PencilPad`, readable only by you. Clearing the marks removes their file, and nothing written while a password field is active is saved.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). Most useful right now: reports from other MacBooks, and ideas for writing without a resting finger.

## Licence

[MIT](LICENSE). The word list is downloaded separately from [FrequencyWords](https://github.com/hermitdave/FrequencyWords) by Hermit Dave (content under CC BY-SA 4.0) and is not part of this repository.

Not made, endorsed or supported by Apple. Apple Pencil, MacBook and macOS are trademarks of Apple Inc.
