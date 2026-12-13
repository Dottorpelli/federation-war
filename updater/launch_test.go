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

func TestInstalledDisplayLauncher(t *testing.T) {
	for _, image := range []bool{false, true} {
		root := makeExistingInstallation(t, image)
		put := func(name, value string) {
			t.Helper()
			path := filepath.Join(root, filepath.FromSlash(name))
			if err := os.MkdirAll(filepath.Dir(path), 0755); err != nil {
				t.Fatal(err)
			}
			if err := os.WriteFile(path, []byte(value), 0644); err != nil {
				t.Fatal(err)
			}
		}
		check := func(want string) {
			t.Helper()
			cmd, err := gameCommand(root)
			if err != nil {
				t.Fatal(err)
			}
			if cmd.Path != filepath.Join(root, want) || cmd.Dir != root || len(cmd.Args) != 1 || cmd.Args[0] != cmd.Path || cmd.Env != nil {
				t.Fatalf("Unexpected invocation: %q, dir %q", cmd.Args, cmd.Dir)
			}
		}
		put("launcher.ini", "Width=2560\nHeight=1440\n")
		put("restta-launcher.exe", "setup without installation manifest")
		check("StarshipTroopers.exe")
		put("stta.exe", "standalone")
		check("stta.exe")
		put("sttafix-backup/files.txt", "N restta-launcher.exe\r\n")
		check("restta-launcher.exe")
		if err := os.Remove(filepath.Join(root, "stta.exe")); err != nil {
			t.Fatal(err)
		}
		check("restta-launcher.exe")
		put("restta-launcher.exe", "")
		if _, err := gameCommand(root); err == nil {
			t.Fatal("empty settings launcher was silently bypassed")
		}
		if err := os.Remove(filepath.Join(root, "restta-launcher.exe")); err != nil {
			t.Fatal(err)
		}
		check("StarshipTroopers.exe")
		got, err := os.ReadFile(filepath.Join(root, "launcher.ini"))
		if err != nil || string(got) != "Width=2560\nHeight=1440\n" {
			t.Fatal("launch changed display preferences")
		}
	}
}

// Use a copy of this test executable as a harmless stand-in for the installed
// dialog. Exercise the actual OS process launch, including spaces in the path.
func TestDisplayLauncherProcess(t *testing.T) {
	if filepath.Base(os.Args[0]) == displayLauncher {
		if _, err := os.Stat("sttafix-backup/files.txt"); err != nil {
			t.Fatal(err)
		}
		if err := os.WriteFile("launched.txt", []byte(filepath.Base(os.Args[0])), 0644); err != nil {
			t.Fatal(err)
		}
		return
	}
	root := filepath.Join(t.TempDir(), "Federation War test")
	if err := os.MkdirAll(filepath.Join(root, "sttafix-backup"), 0755); err != nil {
		t.Fatal(err)
	}
	for _, file := range []string{"sttafix-backup/files.txt", "StarshipTroopers.exe", "stta.exe"} {
		if err := os.WriteFile(filepath.Join(root, file), []byte("fixture"), 0644); err != nil {
			t.Fatal(err)
		}
	}
	exe, err := os.Executable()
	if err != nil {
		t.Fatal(err)
	}
	data, err := os.ReadFile(exe)
	if err != nil {
		t.Fatal(err)
	}
	if err = os.WriteFile(filepath.Join(root, displayLauncher), data, 0755); err != nil {
		t.Fatal(err)
	}
	cmd, err := gameCommand(root)
	if err != nil {
		t.Fatal(err)
	}
	if cmd.Path != filepath.Join(root, displayLauncher) || len(cmd.Args) != 1 {
		t.Fatal("unexpected process", cmd.Args)
	}
	cmd.Args = append(cmd.Args, "-test.run=^TestDisplayLauncherProcess$")
	if out, e := cmd.CombinedOutput(); e != nil {
		t.Fatalf("launcher fixture: %v: %s", e, out)
	}
	got, err := os.ReadFile(filepath.Join(root, "launched.txt"))
	if err != nil || string(got) != displayLauncher {
		t.Fatal("launcher did not use game folder", err)
	}
}
