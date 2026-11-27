package main

/*
#cgo CFLAGS: -std=c11
#cgo LDFLAGS: -framework CoreAudio -framework AudioToolbox -framework CoreFoundation
#include <stdlib.h>
#include "coreaudio.h"
*/
import "C"
import (
	"fmt"
	"unsafe"
)

func listDevices() { C.audio_list() }
func startAudio(a, b, out string, ga, gb float64) error {
	x, y, z := C.CString(a), C.CString(b), C.CString(out)
	defer C.free(unsafe.Pointer(x))
	defer C.free(unsafe.Pointer(y))
	defer C.free(unsafe.Pointer(z))
	if e := C.audio_start(x, y, z, C.float(ga), C.float(gb)); e != 0 {
		return fmt.Errorf("audio start: %d", int(e))
	}
	return nil
}
func stopAudio() { C.audio_stop() }
func readAudio(t int, dst []int16) int {
	return int(C.audio_read(C.int(t), (*C.int16_t)(unsafe.Pointer(&dst[0])), C.uint(len(dst)/2)))
}
func readPeak(t int) uint  { return uint(C.audio_peak(C.int(t))) }
func dropped(t int) uint   { return uint(C.audio_dropped(C.int(t))) }
func underruns(t int) uint { return uint(C.audio_underruns(C.int(t))) }

func trackRate(t int) int     { return int(C.audio_rate(C.int(t))) }
func trackChannels(t int) int { return int(C.audio_channels(C.int(t))) }
