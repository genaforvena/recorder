package main

import (
	"flag"
	"fmt"
	"math"
	"os"
	"os/signal"
	"path/filepath"
	"strings"
	"syscall"
	"time"
)

func meter(p uint) string {
	if p == 0 {
		return "[                    ]   -inf dBFS"
	}
	db := 20 * math.Log10(float64(p)/32768)
	n := int((db + 60) / 3)
	if n < 0 {
		n = 0
	}
	if n > 20 {
		n = 20
	}
	return fmt.Sprintf("[%s%s] %6.1f dBFS", strings.Repeat("#", n), strings.Repeat(" ", 20-n), db)
}
func run() (ret error) {
	a := flag.String("a", "Built-in Microphone", "first input device name")
	b := flag.String("b", "Built-in Input", "second input device name")
	out := flag.String("out", "Built-in Output", "output device name (empty = default)")
	ga := flag.Float64("gain-a", 0.35, "first monitor gain")
	gb := flag.Float64("gain-b", 0.35, "second monitor gain")
	dir := flag.String("dir", "", "output directory (default: timestamped take)")
	list := flag.Bool("list", false, "list audio devices")
	flag.Parse()
	if *list {
		listDevices()
		return nil
	}
	if *a == *b {
		return fmt.Errorf("choose two distinct input devices")
	}
	for _, g := range []float64{*ga, *gb} {
		if math.IsNaN(g) || math.IsInf(g, 0) || g < 0 || g > 4 {
			return fmt.Errorf("gains must be between 0 and 4")
		}
	}
	if *dir == "" {
		*dir = "take-" + time.Now().Format("20060102-150405.000")
	}
	if e := os.Mkdir(*dir, 0755); e != nil {
		return e
	}
	names := []string{"mic.wav", "line.wav", "mix.wav"}
	var files [3]*wav
	defer func() {
		for _, w := range files {
			if w != nil {
				if e := w.close(); ret == nil && e != nil {
					ret = e
				}
			}
		}
	}()
	sig := make(chan os.Signal, 1)
	signal.Notify(sig, os.Interrupt, syscall.SIGTERM)
	defer signal.Stop(sig)
	if e := startAudio(*a, *b, *out, *ga, *gb); e != nil {
		return e
	}
	stopped := false
	defer func() {
		if !stopped {
			stopAudio()
		}
	}()
	for i, n := range names {
		w, e := openWavFormat(filepath.Join(*dir, n), trackRate(i), trackChannels(i))
		if e != nil {
			return e
		}
		files[i] = w
	}
	buf := make([]int16, 8192*2)
	drain := func() error {
		for i, w := range files {
			for {
				n := readAudio(i, buf)
				if n == 0 {
					break
				}
				samples := buf[:n*2]
				if trackChannels(i) == 1 {
					for j := 0; j < n; j++ {
						buf[j] = buf[j*2]
					}
					samples = buf[:n]
				}
				if e := w.write(samples); e != nil {
					return e
				}
			}
		}
		return nil
	}
	fmt.Printf("Recording %s\nA: %s | B: %s | Output: %s\nCtrl+C to stop.\n", *dir, *a, *b, *out)
	tick := time.NewTicker(10 * time.Millisecond)
	defer tick.Stop()
	display := time.NewTicker(100 * time.Millisecond)
	defer display.Stop()
	start := time.Now()
	for {
		select {
		case <-tick.C:
			if e := drain(); e != nil {
				return e
			}
		case <-display.C:
			fmt.Printf("\r%s  A %s  B %s  MIX %s", time.Since(start).Truncate(time.Second), meter(readPeak(0)), meter(readPeak(1)), meter(readPeak(2)))
		case <-sig:
			stopAudio()
			stopped = true
			if e := drain(); e != nil {
				return e
			}
			fmt.Printf("\nDropped recording frames: A=%d B=%d MIX=%d\nMonitor underrun frames: A=%d B=%d\nSaved %s\n", dropped(0), dropped(1), dropped(2), underruns(0), underruns(1), *dir)
			return nil
		}
	}
}
func main() {
	if e := run(); e != nil {
		fmt.Fprintln(os.Stderr, e)
		os.Exit(1)
	}
}
