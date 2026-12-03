# Audio Reaction System

[![MIT License](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE.md)

## Overview

Audio Reaction System is a C++17 prototype that detects a repeatable sound in a live audio stream and emits an event when it matches a recorded reference. It targets Raspberry Pi 5 and is developed by [Cem Akkaya](https://www.cemakkaya.com).

## Features

- Record or load a reference sound from `samples/Sample.wav`.
- Monitor live audio, show input levels, and emit events when the sound matches.
- Adjust the match threshold and listener timing.

## Use cases

The listener matches one recorded sound and emits an event. That event could drive actions such as:

- Trigger a home appliance with a distinctive recorded voice command.
- Switch lights with a hand clap or whistle.
- Listen to computer speakers or another external audio source in a noisy room and react when a chosen sound plays.
- Send an alert when a door chime or recognizable machine sound occurs.
- Start a servo movement or animation on a specific audio cue.

## Build and test

Use a C++17 compiler and CMake 3.16 or newer. On Raspberry Pi OS, install them with `sudo apt update && sudo apt install build-essential cmake`. The `AudioReactionSystem.slnx` solution is also available on Windows.

```sh
cmake -S . -B cmake-build-audio
cmake --build cmake-build-audio --config Debug
ctest --test-dir cmake-build-audio -C Debug --output-on-failure
```

If CMake is unavailable, the prototype can be built directly with `g++` from the repository directory:

```sh
g++ -std=c++17 -O2 -Wall -Wextra AudioReactionSystem/AudioLevelMonitor.cpp AudioReactionSystem/AudioLevelMeter.cpp AudioReactionSystem/AudioSample.cpp AudioReactionSystem/AudioSampleRecorder.cpp AudioReactionSystem/AudioTriggerDetector.cpp -o AudioLevelMonitor
```

## Record and monitor on the Pi

To replace the reference and then listen in the same run, record the first 3.161 seconds of microphone input:

```sh
arecord -D plughw:CARD=Device,DEV=0 -q -f S16_LE -r 16000 -c 1 -t raw | ./AudioLevelMonitor record 3.161
```

From the project directory on the Pi, listen using the default ALSA device (`plughw:CARD=Device,DEV=0`):

```sh
./listen.sh
```

For another microphone, select its ALSA device:

```sh
./listen.sh --device 'plughw:CARD=Other,DEV=0'
```

Run `arecord -L` to find your microphone's device name.

Listener mode fires `TRIGGER startup` immediately. Without a match, it fires `TRIGGER timer` every 29 seconds. A match prints `MATCH`, waits 2 seconds, fires `TRIGGER match`, and restarts the 29-second timer. Matches during the delay are ignored.

Live RMS and peak levels print every half second alongside the events. For example:

```text
TRIGGER startup
RMS 2.4%  Peak 8.1%
MATCH at 5.120s, score 0.836; next trigger in 2.000s
TRIGGER match
```

If `samples/Sample.wav` is missing, record a sample before listening. The default match threshold is `0.5`. To change the threshold or timing, pass optional values to the launcher:

```text
./listen.sh [--device ALSA_DEVICE] [threshold] [repeat_seconds] [match_delay_seconds]
```

For example, `./listen.sh 0.65` requires a closer match. Listening starts only when you run the command.

Press Ctrl+C to stop listening.

## Use the event classes

Feed mono `float` PCM samples to `FAudioSampleRecorder` until `IsComplete()` is true, then call `FinishRecording()` to get the reference. Call `SaveWav("samples/Sample.wav")` to replace the saved reference. For monitoring, call `FAudioSample::LoadWav("samples/Sample.wav")` and construct `FAudioTriggerDetector` with that sample, settings, and a callback. Feed live samples through `AddSamples()` and call `Flush()` when the stream ends. Reference and live audio must use the same sample rate.

The detector first checks for an exact waveform match, then compares energy across frequency bands over time to tolerate phase changes and background audio. Other local recordings in `samples/` are excluded from Git.

## License

Audio Reaction System source code, documentation, and the bundled `samples/Sample.ogg` and `samples/Sample.wav` are released under the [MIT License](LICENSE.md).

## Support

For questions, bugs, or suggestions, open an issue in the repository or contact [Cem Akkaya](https://www.cemakkaya.com).
