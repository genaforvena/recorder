package main

import (
	"encoding/binary"
	"os"
	"path/filepath"
	"testing"
)

func TestWav(t *testing.T) {
	p := filepath.Join(t.TempDir(), "test.wav")
	w, e := openWav(p)
	if e != nil {
		t.Fatal(e)
	}
	if e = w.write([]int16{-32768, 32767, 1, -1}); e != nil {
		t.Fatal(e)
	}
	if e = w.close(); e != nil {
		t.Fatal(e)
	}
	b, e := os.ReadFile(p)
	if e != nil {
		t.Fatal(e)
	}
	if len(b) != 52 || string(b[:4]) != "RIFF" || binary.LittleEndian.Uint32(b[4:]) != 44 || binary.LittleEndian.Uint32(b[40:]) != 8 || binary.LittleEndian.Uint16(b[44:]) != 32768 || binary.LittleEndian.Uint16(b[46:]) != 32767 {
		t.Fatalf("bad wav: %x", b)
	}
}
