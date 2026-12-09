//go:build !windows

package main

import (
	"errors"
	"fmt"
	"os"
	"os/exec"
)

func replaceFile(a, b string) error { return os.Rename(a, b) }
func checkReparse(p string) error {
	f, e := os.Lstat(p)
	if os.IsNotExist(e) {
		return nil
	}
	if e != nil {
		return e
	}
	if f.Mode()&os.ModeSymlink != 0 {
		return errors.New("symlink")
	}
	return nil
}
func lockUpdater(string) (func(), error) { return func() {}, nil }

func quietCommand(name string, args ...string) *exec.Cmd { return exec.Command(name, args...) }
func main() {
	fmt.Println("Federation War Updater requires Windows 10 or later. This build supports core tests only.")
}
