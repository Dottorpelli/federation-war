//go:build windows

package main

import (
	"errors"
	"fmt"
	"os/exec"
	"syscall"
	"unsafe"
)

var kernel = syscall.NewLazyDLL("kernel32.dll")
var move = kernel.NewProc("MoveFileExW")

func replaceFile(src, dst string) error {
	s, e := syscall.UTF16PtrFromString(src)
	if e != nil {
		return e
	}
	d, e := syscall.UTF16PtrFromString(dst)
	if e != nil {
		return e
	}
	r, _, e := move.Call(uintptr(unsafe.Pointer(s)), uintptr(unsafe.Pointer(d)), 9)
	if r == 0 {
		return e
	}
	return nil
}
func checkReparse(p string) error {
	s, e := syscall.UTF16PtrFromString(p)
	if e != nil {
		return e
	}
	attr, e := syscall.GetFileAttributes(s)
	if e != nil {
		if errors.Is(e, syscall.ERROR_FILE_NOT_FOUND) || errors.Is(e, syscall.ERROR_PATH_NOT_FOUND) {
			return nil
		}
		return e
	}
	if attr&0x400 != 0 {
		return fmt.Errorf("Junctions and symbolic links are not allowed: %s", p)
	}
	return nil
}
func lockUpdater(p string) (func(), error) {
	s, e := syscall.UTF16PtrFromString(p)
	if e != nil {
		return nil, e
	}
	h, e := syscall.CreateFile(s, syscall.GENERIC_READ|syscall.GENERIC_WRITE, 0, nil, syscall.OPEN_ALWAYS, syscall.FILE_ATTRIBUTE_NORMAL, 0)
	if e != nil {
		return nil, fmt.Errorf("The updater is already running, or its lock cannot be opened: %w", e)
	}
	return func() { syscall.CloseHandle(h) }, nil
}

func quietCommand(name string, args ...string) *exec.Cmd {
	c := exec.Command(name, args...)
	c.SysProcAttr = &syscall.SysProcAttr{HideWindow: true, CreationFlags: 0x08000000}
	return c
}
