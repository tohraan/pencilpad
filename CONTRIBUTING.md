# Contributing

Thanks for helping. Bug reports, results from other Macs and small pull requests are all welcome.

## Before a pull request

1. Open an issue first for anything bigger than a small fix.
2. Run `./test.sh`. It takes under a minute and needs no trackpad.
3. Keep to one change per pull request.

## Rules that keep the numbers honest

- Claim an improvement only with scores on writing the reader was not trained on. Show before and after.
- Change one thing per experiment, and log it in `EXPERIMENTS.md` even when it fails.
- Session 3 is the final exam. Do not train on it, tune on it or look at it.

## Rules that keep people safe

- **Never call the trackpad's calibration functions** in `MultitouchSupport` (names such as `MTZephyrSet...Calib` or `MTDeviceUpdateDynamicCalibration`). They could spoil someone's trackpad. The only setting PencilPad changes is the click, and it puts it back.
- Every way of quitting, including a crash, must turn the click back on.
- Never commit recordings, models or pictures of handwriting. They are personal. `.gitignore` covers them, so please do not force-add.
- No hardware modifications and no iPad. Working with the bare trackpad is the point of the project.
