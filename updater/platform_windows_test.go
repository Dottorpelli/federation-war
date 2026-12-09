//go:build windows

package main

import (
	"path/filepath"
	"runtime"
	"testing"
	"unsafe"
)

func TestWindowsSingleUpdaterLock(t *testing.T) {
	path := filepath.Join(t.TempDir(), "updater.lock")
	unlock, e := lockUpdater(path)
	if e != nil {
		t.Fatal(e)
	}
	if second, e := lockUpdater(path); e == nil {
		second()
		unlock()
		t.Fatal("Concurrent Windows update lock was accepted")
	}
	unlock()
	unlock, e = lockUpdater(path)
	if e != nil {
		t.Fatal("Lock was not released", e)
	}
	unlock()
}

func TestWindowsDrawItemCallbackMemory(t *testing.T) {
	want := drawItem{CtlType: 4, CtlID: 103, ItemID: 7, ItemAction: 1, ItemState: 16,
		Hwnd: 0x1234, DC: 0x5678, Rc: rect{11, 12, 210, 48}, Data: 0x9abc}
	got := nativeDrawItem(uintptr(unsafe.Pointer(&want)))
	runtime.KeepAlive(&want)
	if got != want {
		t.Fatal("Native DRAWITEMSTRUCT fields were not copied correctly", got, want)
	}
}
