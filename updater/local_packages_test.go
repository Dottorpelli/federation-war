package main

import (
	"encoding/binary"
	"encoding/json"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func localDLLFixture() []byte {
	b := make([]byte, 512)
	copy(b, "MZ")
	binary.LittleEndian.PutUint32(b[0x3c:], 64)
	copy(b[64:], "PE\x00\x00")
	binary.LittleEndian.PutUint16(b[68:], 0x14c)
	binary.LittleEndian.PutUint16(b[70:], 1)
	binary.LittleEndian.PutUint16(b[84:], 224)
	binary.LittleEndian.PutUint16(b[86:], 0x2000)
	binary.LittleEndian.PutUint16(b[88:], 0x10b)
	return b
}

func localFixture(t *testing.T) (map[string][]byte, Manifest) {
	t.Helper()
	files, m := testPackage(t)
	files["stta-re.dll"] = localDLLFixture()
	files["D3D.dll"] = localDLLFixture()
	files["D3D.dll"][400] = 1
	for i := range m.Files {
		m.Files[i].SHA = hash(files[m.Files[i].Path])
	}
	return files, m
}

func TestLocalPackageImportPreservesProvenanceAndInstallRollback(t *testing.T) {
	noGameRunning(t)
	files, m := localFixture(t)
	b, _, _ := sealPackage(t, files, m)
	filename := filepath.Join(t.TempDir(), "candidate.zip")
	if e := os.WriteFile(filename, b, 0600); e != nil {
		t.Fatal(e)
	}
	run, art, ps, e := readLocalPackage(filename)
	if e != nil {
		t.Fatal(e)
	}
	if run.Source != "local-package" || run.HTMLURL != "" || art.DownloadURL != "" || run.Name != "Local build" || len(ps) != 5 {
		t.Fatal(run, art)
	}
	if installedCandidate(State{Source: "public-stable", Commit: run.HeadSHA, PackageSHA: strings.TrimPrefix(art.Digest, "sha256:")}, run, art) {
		t.Fatal("Local source confused with public")
	}
	root := makeExistingInstallation(t, false)
	prior := State{Source: "public-stable", Commit: knownBuilds[0].Commit, Release: knownBuilds[0].Tag}
	put(t, root, "stta-re.dll", "old runtime")
	put(t, root, "D3D.dll", "old renderer")
	put(t, root, "platoons/sg0.plt", "current campaign")
	if e = install(root, ps, run, art, prior); e != nil {
		t.Fatal(e)
	}
	st, e := readState(root)
	if e != nil || st.Source != "local-package" || !installedCandidate(st, run, art) {
		t.Fatal(st, e)
	}
	var j Journal
	e = readJSON(journalPath(root, st.Last), &j)
	if e != nil || j.Source != "local-package" || j.PreviousSource != prior.Source {
		t.Fatal(j, e)
	}
	put(t, root, filepath.ToSlash(filepath.Join(app, "pending")), st.Last)
	if e = restore(root, st.Last, false); e != nil {
		t.Fatal(e)
	}
	restored, e := readState(root)
	if e != nil || restored != prior {
		t.Fatal(restored, e)
	}
	requireFile(t, root, "platoons/sg0.plt", "current campaign")
}

func TestKnownLocalPackageRequiresExactReviewedBytes(t *testing.T) {
	files, m := localFixture(t)
	b, _, a := sealPackage(t, files, m)
	original := knownBuilds
	knownBuilds = append(append([]versionRecord(nil), original...), versionRecord{Commit: m.Commit, Name: "Synthetic Catalog Entry", Summary: "Test only", PackageSHA: hash(b), ManifestSHA: a.ManifestSHA, Size: int64(len(b)), SaveFamily: 1})
	defer func() { knownBuilds = original }()
	run, _, _, e := localPackageBytes(b, "candidate.zip")
	if e != nil || run.Source != "local-verified" || run.Name != "Synthetic Catalog Entry" {
		t.Fatal(run, e)
	}
	// Repack a valid but different archive with the same claimed commit. Both
	// its internal manifest and all file hashes are valid; the external pin rejects it.
	files["FederationWar/ranks.ini"] = []byte("changed defaults")
	for i := range m.Files {
		m.Files[i].SHA = hash(files[m.Files[i].Path])
	}
	changed, _, _ := sealPackage(t, files, m)
	if _, _, _, e = localPackageBytes(changed, "candidate.zip"); e == nil || !strings.Contains(e.Error(), "reviewed") {
		t.Fatal("Known commit accepted different reviewed bytes", e)
	}
}

func TestLocalPackageRejectsWrongPayloadAndArchive(t *testing.T) {
	for _, kind := range []string{"wrong channel", "wrong schema", "missing manifest", "missing DLL", "bad DLL machine", "bad DLL optional header", "DLL offset overflow", "bad file hash", "protected path", "wrong preserve mode", "extra file", "manifest duplicate", "symbols ZIP", "bad manifest", "traversal"} {
		t.Run(kind, func(t *testing.T) {
			files, m := localFixture(t)
			switch kind {
			case "wrong channel":
				m.Channel = "standalone"
			case "wrong schema":
				m.Schema = 2
			case "missing DLL":
				delete(files, "D3D.dll")
				m.Files = m.Files[1:]
			case "bad DLL machine":
				binary.LittleEndian.PutUint16(files["D3D.dll"][68:], 0x8664)
			case "bad DLL optional header":
				binary.LittleEndian.PutUint16(files["D3D.dll"][88:], 0x20b)
			case "DLL offset overflow":
				binary.LittleEndian.PutUint32(files["D3D.dll"][0x3c:], 0xffffffff)
			case "protected path":
				files["launcher.ini"] = []byte("overwrite")
				m.Files = append(m.Files, Entry{"launcher.ini", hash(files["launcher.ini"]), "replace"})
			case "wrong preserve mode":
				for i := range m.Files {
					if m.Files[i].Path == "FederationWar/ui.ini" {
						m.Files[i].Mode = "replace"
					}
				}
			case "extra file":
				files["README-CAREER.md"] = []byte("unlisted")
			case "manifest duplicate":
				m.Files = append(m.Files, m.Files[0])
			case "traversal":
				files["../stta-re.dll"] = []byte("unsafe")
				m.Files = append(m.Files, Entry{"../stta-re.dll", hash(files["../stta-re.dll"]), "replace"})
			}
			if strings.HasPrefix(kind, "bad DLL") || kind == "DLL offset overflow" {
				for i := range m.Files {
					m.Files[i].SHA = hash(files[m.Files[i].Path])
				}
			}
			if kind == "bad file hash" {
				files["stta-re.dll"][400] = 55
			}
			b, _, _ := sealPackage(t, files, m)
			switch kind {
			case "missing manifest":
				delete(files, "fw-update.json")
				b = testZIP(t, files)
			case "symbols ZIP":
				b = testZIP(t, map[string][]byte{"stta-re.pdb": []byte("symbols")})
			case "bad manifest":
				files["fw-update.json"] = []byte("{")
				b = testZIP(t, files)
			}
			if _, _, _, e := localPackageBytes(b, "selected.zip"); e == nil {
				t.Fatal("Invalid local package accepted", kind)
			}
		})
	}
	if _, _, _, e := readLocalPackage(t.TempDir()); e == nil {
		t.Fatal("Directory accepted as ZIP")
	}
}

func TestActualReviewedLocalPackage(t *testing.T) {
	name := os.Getenv("FW_LOCAL_PACKAGE")
	if name == "" {
		t.Skip("Set FW_LOCAL_PACKAGE to validate a reviewed cumulative package")
	}
	run, art, ps, e := readLocalPackage(name)
	if e != nil {
		t.Fatal(e)
	}
	reviewed, known := knownBuild(run.HeadSHA)
	if !known || run.Source != "local-verified" || len(ps) != reviewed.PayloadFiles {
		t.Fatal(run, len(ps))
	}
	b, _ := json.Marshal(map[string]any{"name": run.Name, "commit": run.HeadSHA, "source": run.Source, "package_sha256": strings.TrimPrefix(art.Digest, "sha256:"), "manifest_sha256": art.ManifestSHA, "files": len(ps)})
	t.Log(string(b))
}
