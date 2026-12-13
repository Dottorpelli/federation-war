package main

import (
	"os"
	"os/exec"
	"path/filepath"
)

const displayLauncher = "restta-launcher.exe"

// re-stta 0.3.1 installs a copy of setup as its settings dialog. It
// enters launcher mode only beside StarshipTroopers.exe and the original
// setup manifest. Play then reapplies the display mode, size and UI scale.
func nativeLauncherPath(root string) (string, error) {
	manifest, err := installedPath(root, "sttafix-backup/files.txt")
	if err != nil {
		return "", err
	}
	if info, e := os.Lstat(manifest); e == nil && info.Mode().IsRegular() {
		path := filepath.Join(root, displayLauncher)
		if _, e = os.Lstat(path); !os.IsNotExist(e) {
			if e != nil {
				return "", e
			}
			if err = requiredInstalledFile(root, displayLauncher); err != nil {
				return "", err
			}
			if err = requiredInstalledFile(root, "StarshipTroopers.exe"); err != nil {
				return "", err
			}
			return path, nil
		}
	} else if e != nil && !os.IsNotExist(e) {
		return "", e
	}

	// A manual install may only have the standalone rebuild launcher.
	// Don't run an uninstalled setup copy or an original game executable
	// when an explicit stta.exe is available.
	name := "stta.exe"
	_, err = os.Lstat(filepath.Join(root, name))
	if os.IsNotExist(err) {
		name = "StarshipTroopers.exe"
	} else if err != nil {
		return "", err
	}
	if err = requiredInstalledFile(root, name); err != nil {
		return "", err
	}
	return filepath.Join(root, name), nil
}

// Use the same game directory and no command-line overrides, regardless of
// which edition of the updater started the launcher.
func gameCommand(root string) (*exec.Cmd, error) {
	path, err := nativeLauncherPath(root)
	if err != nil {
		return nil, err
	}
	cmd := exec.Command(path)
	cmd.Dir = root
	return cmd, nil
}
