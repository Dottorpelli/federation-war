package main

import (
	"os"
	"path/filepath"
)

// The upstream setup installs its rebuild launcher as StarshipTroopers.exe.
// Developer/manual installations keep stta.exe beside the original game EXE.
// Prefer that explicit rebuild launcher so this button never bypasses it.
func nativeLauncherPath(root string) (string, error) {
	name := "stta.exe"
	_, err := os.Lstat(filepath.Join(root, name))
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
