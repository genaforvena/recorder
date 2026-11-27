# recorder

A dependency-free Go + cgo recorder for Intel macOS. Targets High Sierra (Go 1.20 and an installed Apple clang/SDK). Native CoreAudio build and device operation have not been tested on macOS.

```sh
CGO_ENABLED=1 go build -o recorder .
./recorder -list
./recorder
# Example: substitute the actual device name from -list
./recorder -b 'Bose SoundLink Revolve' -gain-a 0.5 -gain-b 0.35
```

Use wired headphones at low volume, with Built-in Output selected; avoid speaker feedback. Ctrl+C stops and finalises three 44.1 kHz 16-bit stereo WAVs in a fresh take directory. `mic.wav` and `line.wav` retain the stereo PCM delivered by their respective queues; `mix.wav` contains the duplicated-mono digital mix queued for playback, before hardware volume. Gain flags affect the mix only. Device list includes output and virtual devices; not all are valid inputs. Bluetooth may reject the requested stereo format, or perform conversion; check actual device support. Built-in Input is a line-level input, not a headset microphone input.

The C callbacks use bounded single-producer/single-consumer rings, with disk writes in Go. Independent clocks are not aligned or resampled by this application; start offsets, drift, underruns and dropped frames are possible. The monitor may acquire additional delay as its buffer fills. The mix includes startup silence and potentially queued but unplayed samples at stop. A full ring drops new frames; recording-drop counts are printed at exit. No live gain controls or Android network source yet. WAV sizes are capped by the RIFF 32-bit length. Ctrl+C is required for orderly file finalisation.

Portable WAV test: `go test wav.go wav_test.go`.
