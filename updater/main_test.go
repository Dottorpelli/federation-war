package main

import (
	"encoding/json"
	"os"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
)

func noGameRunning(t *testing.T) {
	t.Helper()
	if runtime.GOOS == "windows" {
		return
	} // Exercise the real tasklist path on Windows CI.
	bin := t.TempDir()
	if e := os.WriteFile(filepath.Join(bin, "tasklist.exe"), []byte("#!/bin/sh\necho '\"explorer.exe\",\"1\"'\n"), 0755); e != nil {
		t.Fatal(e)
	}
	t.Setenv("PATH", bin+string(os.PathListSeparator)+os.Getenv("PATH"))
}
func put(t *testing.T, root, path, text string) {
	t.Helper()
	if e := writeAtomic(filepath.Join(root, filepath.FromSlash(path)), []byte(text)); e != nil {
		t.Fatal(e)
	}
}
func requireFile(t *testing.T, root, path, want string) {
	t.Helper()
	b, e := os.ReadFile(filepath.Join(root, filepath.FromSlash(path)))
	if e != nil || string(b) != want {
		t.Fatalf("%s: wanted %q, got %q (%v)", path, want, b, e)
	}
}
func syntheticPayload(t *testing.T) ([]Payload, Run, Artifact) {
	t.Helper()
	files, m := testPackage(t)
	b, r, a := sealPackage(t, files, m)
	ps, e := payload(b, r, a)
	if e != nil {
		t.Fatal(e)
	}
	return ps, r, a
}

func TestInstallPreservesPersonalFilesAndRollbackRestoresBothDLLs(t *testing.T) {
	noGameRunning(t)
	root := makeExistingInstallation(t, false)
	old := map[string]string{
		"stta-re.dll": "old runtime", "D3D.dll": "old renderer",
		"FederationWar/ui.ini": "player HUD settings", "FederationWar/ranks.ini": "old ranks",
		"launcher.ini": "player launcher", "portraits/myface.ppm": "player portrait",
		"sessione/career.fw": "campaign progress", "platoons/sg0.plt": "current campaign",
		"FederationWar/cache/hud-fonts/local.bmp": "generated local cache",
	}
	for p, b := range old {
		put(t, root, p, b)
	}
	prior := State{Artifact: 923, Commit: strings.Repeat("a", 40)} // A private v2 installation record.
	if e := writeJSON(statePath(root), prior); e != nil {
		t.Fatal(e)
	}
	ps, r, a := syntheticPayload(t)
	if e := install(root, ps, r, a, prior); e != nil {
		t.Fatal(e)
	}
	for _, p := range ps {
		if p.Mode == "replace" {
			requireFile(t, root, p.Path, string(p.Data))
		}
	}
	for _, p := range []string{"FederationWar/ui.ini", "launcher.ini", "portraits/myface.ppm", "sessione/career.fw", "platoons/sg0.plt", "FederationWar/cache/hud-fonts/local.bmp"} {
		requireFile(t, root, p, old[p])
	}
	st, e := readState(root)
	if e != nil || !installedCandidate(st, r, a) || st.Last == "" {
		t.Fatal(st, e)
	}
	requireFile(t, root, filepath.ToSlash(filepath.Join(app, "backups", st.Last, "files", "D3D.dll")), "old renderer")
	requireFile(t, root, filepath.ToSlash(filepath.Join(app, "backups", st.Last, "save-snapshot", "platoons", "sg0.plt")), "current campaign")
	put(t, root, "platoons/sg0.plt", "newer campaign after playing")
	put(t, root, filepath.ToSlash(filepath.Join(app, "pending")), st.Last)
	if e = restore(root, st.Last, false); e != nil {
		t.Fatal(e)
	}
	for p, b := range old {
		if p != "platoons/sg0.plt" {
			requireFile(t, root, p, b)
		}
	}
	requireFile(t, root, "platoons/sg0.plt", "newer campaign after playing")
	if exists(filepath.Join(root, "FederationWar/medals/00_SealOfReturn_hd.png")) {
		t.Fatal("Rollback kept a newly installed file")
	}
	got, e := readState(root)
	if e != nil || got != prior {
		t.Fatal("Previous v2 update state was not restored", got, e)
	}
	if id, e := pending(root); e != nil || id != "" {
		t.Fatal("Rollback left pending recovery", id, e)
	}
}
func TestRollbackConflictAndInterruptedRecovery(t *testing.T) {
	noGameRunning(t)
	root := makeExistingInstallation(t, true)
	put(t, root, "stta-re.dll", "old runtime")
	put(t, root, "D3D.dll", "old renderer")
	ps, r, a := syntheticPayload(t)
	if e := install(root, ps, r, a, State{}); e != nil {
		t.Fatal(e)
	}
	st, _ := readState(root)
	put(t, root, "D3D.dll", "third party change")
	put(t, root, filepath.ToSlash(filepath.Join(app, "pending")), st.Last)
	if e := restore(root, st.Last, false); e == nil || !strings.Contains(e.Error(), "rollback cancelled") {
		t.Fatal("Changed files did not block rollback", e)
	}
	requireFile(t, root, "stta-re.dll", "new runtime DLL fixture")
	requireFile(t, root, "D3D.dll", "third party change")
	// An interrupted transaction can contain both original and updated files.
	put(t, root, "D3D.dll", "old renderer")
	if e := restore(root, st.Last, true); e != nil {
		t.Fatal(e)
	}
	requireFile(t, root, "stta-re.dll", "old runtime")
	requireFile(t, root, "D3D.dll", "old renderer")
}
func TestNoChangesKeepsPreviousRollbackAndAcceptsMissingPreservedSettings(t *testing.T) {
	noGameRunning(t)
	root := makeExistingInstallation(t, false)
	ps, r, a := syntheticPayload(t)
	if e := install(root, ps, r, a, State{}); e != nil {
		t.Fatal(e)
	}
	requireFile(t, root, "FederationWar/ui.ini", "[UI]\nScale=150\n")
	first, _ := readState(root)
	if e := install(root, ps, r, a, first); e != nil {
		t.Fatal(e)
	}
	second, _ := readState(root)
	if second.Last != first.Last {
		t.Fatal("Unchanged reinstall discarded the useful rollback", first, second)
	}
}
func TestMutationBoundaryRejectsModifiedPreparedPayload(t *testing.T) {
	noGameRunning(t)
	for _, kind := range []string{"modified bytes", "missing renderer", "duplicate file", "protected file"} {
		t.Run(kind, func(t *testing.T) {
			root := makeExistingInstallation(t, false)
			put(t, root, "stta-re.dll", "old runtime")
			ps, r, a := syntheticPayload(t)
			switch kind {
			case "modified bytes":
				ps[0].Data = []byte("changed after preview")
			case "missing renderer":
				for i, p := range ps {
					if p.Path == "D3D.dll" {
						ps = append(ps[:i], ps[i+1:]...)
						break
					}
				}
			case "duplicate file":
				ps = append(ps, ps[0])
			case "protected file":
				ps = append(ps, Payload{Entry{"launcher.ini", hash([]byte("wrong")), "replace"}, []byte("wrong")})
			}
			if e := install(root, ps, r, a, State{}); e == nil {
				t.Fatal("Unsafe prepared payload installed")
			}
			requireFile(t, root, "stta-re.dll", "old runtime")
		})
	}
}
func TestBackupAndPayloadSymlinksAreRejected(t *testing.T) {
	noGameRunning(t)
	for _, target := range []string{"FederationWar", filepath.Join(app, "backups")} {
		t.Run(target, func(t *testing.T) {
			root := makeExistingInstallation(t, false)
			elsewhere := t.TempDir()
			p := filepath.Join(root, target)
			if e := os.MkdirAll(filepath.Dir(p), 0755); e != nil {
				t.Fatal(e)
			}
			if e := os.Symlink(elsewhere, p); e != nil {
				t.Skipf("Host cannot create test symlinks: %v", e)
			}
			ps, r, a := syntheticPayload(t)
			if e := install(root, ps, r, a, State{}); e == nil {
				t.Fatal("Linked installation destination accepted")
			}
			entries, e := os.ReadDir(elsewhere)
			if e != nil || len(entries) != 0 {
				t.Fatal("Files escaped the game directory", entries, e)
			}
		})
	}
}
func TestActualStablePackageInstallAndRollback(t *testing.T) {
	path := os.Getenv("FW_PUBLIC_PACKAGE")
	if path == "" {
		t.Skip("FW_PUBLIC_PACKAGE not supplied")
	}
	data, e := os.ReadFile(path)
	if e != nil {
		t.Fatal(e)
	}
	files, e := zipFiles(data)
	if e != nil {
		t.Fatal(e)
	}
	var m Manifest
	if e = json.Unmarshal(files["fw-update.json"], &m); e != nil {
		t.Fatal(e)
	}
	r := Run{ID: 1, HeadSHA: m.Commit, Tag: "v0.1.0"}
	a := Artifact{ID: 2, Digest: "sha256:" + hash(data), Size: int64(len(data)), ManifestSHA: hash(files["fw-update.json"])}
	ps, e := payload(data, r, a)
	if e != nil {
		t.Fatal(e)
	}
	if pins := reviewedPins(m.Commit); pins != nil {
		build, ok := knownBuild(m.Commit)
		if !ok || len(ps) != build.PayloadFiles || validateRenderer(ps[:len(ps)-1], m.Commit, a) == nil ||
			validateRenderer(ps, "unrecognized", a) == nil {
			t.Fatal("Partial or unrecognized renderer set accepted")
		}
		for i, p := range ps {
			if _, pinned := pins[p.Path]; pinned {
				copySet := append([]Payload(nil), ps...)
				copySet[i].Data = []byte("modified")
				copySet[i].SHA = hash(copySet[i].Data)
				if validateRenderer(copySet, m.Commit, a) == nil {
					t.Fatal("Changed renderer file accepted", p.Path)
				}
			}
		}
	}
	reviewed, known := knownBuild(m.Commit)
	if !known || reviewed.PayloadFiles != len(ps) || reviewed.PackageSHA != hash(data) ||
		reviewed.ManifestSHA != a.ManifestSHA || reviewed.Size != int64(len(data)) {
		t.Fatalf("Actual stable package differs from its reviewed catalog identity: commit=%s files=%d", m.Commit, len(ps))
	}
	noGameRunning(t)
	root := makeExistingInstallation(t, false)
	personal := map[string]string{"FederationWar/ui.ini": "player HUD", "FederationWar/medals.ini": "player medals", "FederationWar/enemies.ini": "player enemies", "FederationWar/visuals.ini": "Classic visuals", "launcher.ini": "player launcher", "portraits/me.png": "my portrait", "platoons/sg0.plt": "my save", "sessione/career.fw": "my career"}
	for p, b := range personal {
		put(t, root, p, b)
	}
	put(t, root, "stta-re.dll", "previous engine")
	put(t, root, "D3D.dll", "previous renderer")
	if e = install(root, ps, r, a, State{}); e != nil {
		t.Fatal(e)
	}
	for _, p := range ps {
		if p.Mode == "replace" {
			b, e := os.ReadFile(filepath.Join(root, filepath.FromSlash(p.Path)))
			if e != nil || hash(b) != p.SHA {
				t.Fatal("Actual installed payload mismatch", p.Path, e)
			}
		}
	}
	for p, b := range personal {
		requireFile(t, root, p, b)
	}
	st, e := readState(root)
	if e != nil {
		t.Fatal(e)
	}
	put(t, root, filepath.ToSlash(filepath.Join(app, "pending")), st.Last)
	if e = restore(root, st.Last, false); e != nil {
		t.Fatal(e)
	}
	requireFile(t, root, "stta-re.dll", "previous engine")
	requireFile(t, root, "D3D.dll", "previous renderer")
	for p, b := range personal {
		requireFile(t, root, p, b)
	}
}
