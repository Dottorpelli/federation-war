package main

import (
	"os"
	"path/filepath"
	"testing"
)

func TestNativeLauncherUsesTheInstalledRebuild(t *testing.T) {
	root := makeExistingInstallation(t, false)
	launcher, err := nativeLauncherPath(root)
	if err != nil || launcher != filepath.Join(root, "StarshipTroopers.exe") {
		t.Fatal("The upstream setup launcher was not selected", launcher, err)
	}
	explicit := filepath.Join(root, "stta.exe")
	if err = os.WriteFile(explicit, []byte("test fixture; not executable game data"), 0644); err != nil {
		t.Fatal(err)
	}
	launcher, err = nativeLauncherPath(root)
	if err != nil || launcher != explicit {
		t.Fatal("The developer rebuild launcher must take precedence over the original EXE", launcher, err)
	}
	if err = os.WriteFile(explicit, nil, 0644); err != nil {
		t.Fatal(err)
	}
	if _, err = nativeLauncherPath(root); err == nil {
		t.Fatal("An empty explicit rebuild launcher must not fall back to the original EXE")
	}
	if err = os.Remove(explicit); err != nil {
		t.Fatal(err)
	}
	if err = os.Mkdir(explicit, 0755); err != nil {
		t.Fatal(err)
	}
	if _, err = nativeLauncherPath(root); err == nil {
		t.Fatal("A directory must not be used as a rebuild launcher")
	}
}
