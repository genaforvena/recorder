package main

import (
	"encoding/binary"
	"fmt"
	"io"
	"os"
)

type wav struct {
	f              *os.File
	bytes          uint32
	rate, channels int
	buf            []byte
}

func openWav(path string) (*wav, error) {
	return openWavFormat(path, 44100, 2)
}
func openWavFormat(path string, rate, channels int) (*wav, error) {
	f, e := os.Create(path)
	if e != nil {
		return nil, e
	}
	w := &wav{f: f, rate: rate, channels: channels, buf: make([]byte, 8192*4)}
	if e = w.header(); e != nil {
		f.Close()
		return nil, e
	}
	return w, nil
}
func (w *wav) header() error {
	var h [44]byte
	copy(h[:], "RIFF")
	binary.LittleEndian.PutUint32(h[4:], 36+w.bytes)
	copy(h[8:], "WAVEfmt ")
	binary.LittleEndian.PutUint32(h[16:], 16)
	binary.LittleEndian.PutUint16(h[20:], 1)
	binary.LittleEndian.PutUint16(h[22:], uint16(w.channels))
	binary.LittleEndian.PutUint32(h[24:], uint32(w.rate))
	binary.LittleEndian.PutUint32(h[28:], uint32(w.rate*w.channels*2))
	binary.LittleEndian.PutUint16(h[32:], uint16(w.channels*2))
	binary.LittleEndian.PutUint16(h[34:], 16)
	copy(h[36:], "data")
	binary.LittleEndian.PutUint32(h[40:], w.bytes)
	_, e := w.f.Write(h[:])
	return e
}
func (w *wav) write(s []int16) error {
	n := len(s) * 2
	if uint64(w.bytes)+uint64(n) > uint64(^uint32(0))-36 {
		return fmt.Errorf("WAV size limit reached")
	}
	if n > len(w.buf) {
		w.buf = make([]byte, n)
	}
	for i, v := range s {
		binary.LittleEndian.PutUint16(w.buf[i*2:], uint16(v))
	}
	m, e := w.f.Write(w.buf[:n])
	w.bytes += uint32(m)
	if e == nil && m != n {
		e = io.ErrShortWrite
	}
	return e
}
func (w *wav) close() error {
	_, e := w.f.Seek(0, 0)
	if e == nil {
		e = w.header()
	}
	ce := w.f.Close()
	if e != nil {
		return e
	}
	return ce
}
