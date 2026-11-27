# recorder v2
Go 1.20 + Apple clang, no external dependencies. Build on Intel macOS:

    CGO_ENABLED=1 go build -o recorder .
    ./recorder -list
    ./recorder -a 'Built-in Microphone' -b 'Bose Revolve SoundLink' -out 'Built-in Output'

Select a device by exact name or UID printed by -list. Names are filtered by input/output direction; ambiguous matches fail. Inputs support one or two channels at their reported nominal rates, captured as signed 16-bit PCM. Output remains 44.1 kHz stereo (use Built-in Output). The monitor uses streaming linear interpolation, a roughly 40 ms initial/rebuffer target, and fixed gains. Each take contains mic.wav and line.wav at their respective capture rates/channel counts and mix.wav at 44.1 kHz stereo. Ctrl+C finalises WAVs. Use wired headphones at low volume.

No adaptive clock drift correction, sample-accurate alignment, Android transport or high-quality anti-aliasing for downsampling yet. Bluetooth adds latency and may reject a format even when it reports that format. Monitor underrun counts include initial buffering; disk rings report recording drops. Mix is PCM queued for playback, before hardware volume; it can contain queued but unplayed samples at stop. Native macOS compilation and operation are unverified. Portable WAV tests: go test wav.go wav_test.go.
