// Federation War version-selecting updater.
// Adapted from the owner's native FW-Updater-v2; the installer/journal format
// remains compatible while private Actions and credential access are removed.
package main

import (
	"archive/zip"
	"bytes"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"sort"
	"strings"
	"time"
)

const channel = "legacy-0.3.1"
const maxDownload int64 = 512 << 20
const maxExpanded uint64 = 512 << 20
const app = ".fw-updater"

type Entry struct {
	Path string `json:"path"`
	SHA  string `json:"sha256"`
	Mode string `json:"mode"`
}
type Manifest struct {
	Schema  int     `json:"schema"`
	Channel string  `json:"channel"`
	Commit  string  `json:"commit"`
	Files   []Entry `json:"files"`
}
type Payload struct {
	Entry
	Data []byte
}
type Change struct {
	Path    string `json:"path"`
	Existed bool   `json:"existed"`
	Before  string `json:"before"`
	After   string `json:"after"`
}
type Journal struct {
	Version            int      `json:"version"`
	ID                 string   `json:"id"`
	Commit             string   `json:"commit"`
	Artifact           int64    `json:"artifact"`
	PreviousArtifact   int64    `json:"previous_artifact"`
	PreviousCommit     string   `json:"previous_commit"`
	PreviousLast       string   `json:"previous_last"`
	Source             string   `json:"source,omitempty"`
	Release            string   `json:"release,omitempty"`
	PackageSHA         string   `json:"package_sha256,omitempty"`
	PreviousSource     string   `json:"previous_source,omitempty"`
	PreviousRelease    string   `json:"previous_release,omitempty"`
	PreviousPackageSHA string   `json:"previous_package_sha256,omitempty"`
	State              string   `json:"state"`
	Changes            []Change `json:"changes"`
}
type State struct {
	Artifact   int64  `json:"artifact"`
	Commit     string `json:"commit"`
	Last       string `json:"last"`
	Source     string `json:"source,omitempty"`
	Release    string `json:"release,omitempty"`
	PackageSHA string `json:"package_sha256,omitempty"`
}

func hash(b []byte) string                  { s := sha256.Sum256(b); return hex.EncodeToString(s[:]) }
func fail(format string, args ...any) error { return fmt.Errorf(format, args...) }
func exists(path string) bool               { _, e := os.Stat(path); return e == nil }
func gitroot(root string) bool              { return existingInstallation(root) == nil }
func decodeJSON(b []byte, v any) error {
	d := json.NewDecoder(bytes.NewReader(b))
	d.DisallowUnknownFields()
	if e := d.Decode(v); e != nil {
		return e
	}
	if e := d.Decode(new(any)); e != io.EOF {
		return errors.New("Unexpected trailing JSON data")
	}
	return nil
}

// Check every existing path component, including updater backup/state paths.
func checkPathComponents(path string) error {
	p, e := filepath.Abs(path)
	if e != nil {
		return e
	}
	for {
		if e = checkReparse(p); e != nil {
			return e
		}
		parent := filepath.Dir(p)
		if parent == p {
			return nil
		}
		p = parent
	}
}
func safePath(p string) error {
	if p == "" || len(p) > 220 || strings.ContainsAny(p, "\\:\x00\r\n") || strings.HasPrefix(p, "/") {
		return fail("Invalid relative path: %q", p)
	}
	parts := strings.Split(p, "/")
	for _, s := range parts {
		if s == "" || s == "." || s == ".." || strings.HasSuffix(s, ".") || strings.HasSuffix(s, " ") || strings.ContainsAny(s, "<>\"|?*") {
			return fail("Invalid relative path: %q", p)
		}
		stem := strings.ToUpper(strings.Split(s, ".")[0])
		if stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL" || stem == "CONIN$" || stem == "CONOUT$" || (len(stem) == 4 && (strings.HasPrefix(stem, "COM") || strings.HasPrefix(stem, "LPT")) && stem[3] >= '0' && stem[3] <= '9') {
			return fail("Reserved Windows filename: %q", p)
		}
	}
	l := strings.ToLower(p)
	first := strings.ToLower(parts[0])
	last := strings.ToLower(parts[len(parts)-1])
	switch first {
	case ".fw-updater", ".git", "platoons", "sessione", "portraits", "saves", "savegames", "sttafix-backup":
		return fail("Protected game path: %s", p)
	}
	if strings.HasSuffix(l, ".plt") || strings.HasSuffix(l, ".sav") || strings.HasSuffix(l, ".fw") || last == "launcher.ini" || last == "restta.ini" || (strings.HasSuffix(last, ".exe") && p != "FederationWar/Renderer/FW-Renderer.exe") || last == "d3d_orig.dll" || last == "d3d.dll.original" || last == "stta-d3d-image.bin" || last == "stta-image.bin" {
		return fail("Protected or incompatible file: %s", p)
	}
	return nil
}
func zipFiles(data []byte) (map[string][]byte, error) {
	z, e := zip.NewReader(bytes.NewReader(data), int64(len(data)))
	if e != nil {
		return nil, e
	}
	m := map[string][]byte{}
	seen := map[string]bool{}
	var total uint64
	if len(z.File) > 2048 {
		return nil, errors.New("The archive contains too many entries")
	}
	for _, f := range z.File {
		if f.FileInfo().IsDir() {
			continue
		}
		if !f.Mode().IsRegular() {
			return nil, errors.New("The ZIP contains a non-regular file")
		}
		p := f.Name
		if e = safePath(p); e != nil {
			return nil, e
		}
		key := strings.ToLower(p)
		if seen[key] {
			return nil, fail("Duplicate ZIP file: %s", p)
		}
		seen[key] = true
		if f.UncompressedSize64 > maxExpanded-total {
			return nil, errors.New("The expanded archive exceeds the allowed size")
		}
		total += f.UncompressedSize64
		rc, e := f.Open()
		if e != nil {
			return nil, e
		}
		b, e := io.ReadAll(io.LimitReader(rc, int64(f.UncompressedSize64)+1))
		rc.Close()
		if e != nil {
			return nil, e
		}
		if uint64(len(b)) != f.UncompressedSize64 {
			return nil, errors.New("The ZIP entry size is incorrect")
		}
		m[p] = b
	}
	return m, nil
}
func payload(data []byte, run Run, art Artifact) ([]Payload, error) {
	expected, e := digestSHA(art.Digest)
	if e != nil {
		return nil, e
	}
	if int64(len(data)) != art.Size || hash(data) != expected {
		return nil, errors.New("The package does not match the stable release SHA-256 and size")
	}
	files, e := zipFiles(data)
	if e != nil {
		return nil, e
	}
	manifestBytes, ok := files["fw-update.json"]
	if !ok || !shaPattern.MatchString(art.ManifestSHA) || hash(manifestBytes) != art.ManifestSHA {
		return nil, errors.New("The package manifest does not match the stable descriptor SHA-256")
	}
	var manifest Manifest
	if e = decodeJSON(manifestBytes, &manifest); e != nil {
		return nil, e
	}
	delete(files, "fw-update.json")
	if manifest.Schema != 1 || manifest.Channel != channel || manifest.Commit != run.HeadSHA || !commitPattern.MatchString(manifest.Commit) || len(manifest.Files) != len(files) {
		return nil, errors.New("The package manifest is incompatible or incomplete")
	}
	for _, name := range []string{"stta-re.dll", "D3D.dll"} {
		if len(files[name]) == 0 {
			return nil, fail("Missing required cumulative runtime file: %s", name)
		}
	}
	out := make([]Payload, 0, len(files))
	seen := map[string]bool{}
	for _, f := range manifest.Files {
		if e = validateStablePayloadPath(f.Path, f.Mode); e != nil {
			return nil, e
		}
		key := strings.ToLower(f.Path)
		if seen[key] {
			return nil, errors.New("Duplicate entry in the package manifest")
		}
		seen[key] = true
		b, ok := files[f.Path]
		if !ok || !shaPattern.MatchString(f.SHA) || f.SHA != hash(b) {
			return nil, fail("Package file hash mismatch: %s", f.Path)
		}
		out = append(out, Payload{f, b})
	}
	if err := validateRenderer(out, run.HeadSHA, art); err != nil {
		return nil, err
	}
	sort.Slice(out, func(i, j int) bool { return out[i].Path < out[j].Path })
	return out, nil
}
func guard(root, rel string) (string, error) {
	if e := safePath(rel); e != nil {
		return "", e
	}
	p := root
	for _, part := range strings.Split(rel, "/") {
		p = filepath.Join(p, part)
		if e := checkReparse(p); e != nil {
			return "", e
		}
	}
	return p, nil
}
func readJSON(path string, v any) error {
	if e := checkPathComponents(path); e != nil {
		return e
	}
	b, e := os.ReadFile(path)
	if e != nil {
		return e
	}
	return json.Unmarshal(b, v)
}
func writeJSON(path string, v any) error {
	b, e := json.MarshalIndent(v, "", "  ")
	if e != nil {
		return e
	}
	return writeAtomic(path, b)
}
func writeAtomic(path string, b []byte) error {
	if e := checkPathComponents(path); e != nil {
		return e
	}
	if e := os.MkdirAll(filepath.Dir(path), 0755); e != nil {
		return e
	}
	f, e := os.CreateTemp(filepath.Dir(path), ".fw-update-*")
	if e != nil {
		return e
	}
	name := f.Name()
	defer os.Remove(name)
	if _, e = f.Write(b); e != nil {
		f.Close()
		return e
	}
	if e = f.Sync(); e != nil {
		f.Close()
		return e
	}
	if e = f.Close(); e != nil {
		return e
	}
	return replaceFile(name, path)
}
func statePath(root string) string { return filepath.Join(root, app, "state.json") }
func readState(root string) (State, error) {
	var s State
	e := readJSON(statePath(root), &s)
	if os.IsNotExist(e) {
		return s, nil
	}
	return s, e
}
func journalPath(root, id string) string {
	return filepath.Join(root, app, "backups", id, "journal.json")
}
func validID(s string) bool {
	if len(s) < 1 || len(s) > 60 {
		return false
	}
	for _, c := range s {
		if !(c >= '0' && c <= '9' || c == '-' || c == 'T' || c == 'Z') {
			return false
		}
	}
	return true
}
func pending(root string) (string, error) {
	if e := checkPathComponents(filepath.Join(root, app, "pending")); e != nil {
		return "", e
	}
	b, e := os.ReadFile(filepath.Join(root, app, "pending"))
	if os.IsNotExist(e) {
		return "", nil
	}
	if e != nil {
		return "", e
	}
	s := strings.TrimSpace(string(b))
	if !validID(s) {
		return "", errors.New("Invalid update journal")
	}
	return s, nil
}
func restore(root, id string, force bool) error {
	if !validID(id) {
		return errors.New("Invalid backup identifier")
	}
	var j Journal
	if e := readJSON(journalPath(root, id), &j); e != nil {
		return e
	}
	if j.ID != id || j.Version != 1 {
		return errors.New("Invalid update journal")
	}
	for _, ch := range j.Changes {
		p, e := guard(root, ch.Path)
		if e != nil {
			return e
		}
		if ch.Existed {
			backupPath := filepath.Join(root, app, "backups", id, "files", filepath.FromSlash(ch.Path))
			if e := checkPathComponents(backupPath); e != nil {
				return e
			}
			b, e := os.ReadFile(backupPath)
			if e != nil || hash(b) != ch.Before {
				return fail("Damaged backup: %s", ch.Path)
			}
		}
		b, re := os.ReadFile(p)
		afterOK := re == nil && hash(b) == ch.After
		beforeOK := (ch.Existed && re == nil && hash(b) == ch.Before) || (!ch.Existed && os.IsNotExist(re))
		if !afterOK && !(force && beforeOK) {
			return fail("File changed after the update: %s; rollback cancelled", ch.Path)
		}
	}
	for _, ch := range j.Changes {
		p, e := guard(root, ch.Path)
		if e != nil {
			return e
		}
		if ch.Existed {
			backupPath := filepath.Join(root, app, "backups", id, "files", filepath.FromSlash(ch.Path))
			if e := checkPathComponents(backupPath); e != nil {
				return e
			}
			b, e := os.ReadFile(backupPath)
			if e != nil {
				return e
			}
			if e = writeAtomic(p, b); e != nil {
				return e
			}
		} else {
			if e = os.Remove(p); e != nil && !os.IsNotExist(e) {
				return e
			}
		}
	}
	if e := writeJSON(statePath(root), State{Artifact: j.PreviousArtifact, Commit: j.PreviousCommit, Last: j.PreviousLast, Source: j.PreviousSource, Release: j.PreviousRelease, PackageSHA: j.PreviousPackageSHA}); e != nil {
		return e
	}
	j.State = "rolled_back"
	if e := writeJSON(journalPath(root, id), j); e != nil {
		return e
	}
	return os.Remove(filepath.Join(root, app, "pending"))
}
func install(root string, ps []Payload, run Run, art Artifact, st State) error {
	if err := validateRenderer(ps, run.HeadSHA, art); err != nil {
		return err
	}
	if source := runSource(run); source != "public-stable" && source != "local-verified" && source != "local-package" {
		return errors.New("Unknown update source")
	}
	if e := existingInstallation(root); e != nil {
		return e
	}
	if id, e := pending(root); e != nil || id != "" {
		return errors.New("Recover the interrupted update before installing")
	}
	seen := map[string]bool{}
	for _, f := range ps {
		if e := validateStablePayloadPath(f.Path, f.Mode); e != nil {
			return e
		}
		key := strings.ToLower(f.Path)
		if seen[key] || f.SHA != hash(f.Data) {
			return errors.New("The prepared update has changed or contains duplicate files")
		}
		seen[key] = true
	}
	if !seen["stta-re.dll"] || !seen["d3d.dll"] {
		return errors.New("Both matching runtime DLLs are required")
	}
	if e := gameClosed(); e != nil {
		return e
	}
	id := time.Now().UTC().Format("20060102T150405Z") + fmt.Sprintf("-%d-%d", art.ID, time.Now().UnixNano())
	if !validID(id) {
		return errors.New("Invalid update identifier")
	}
	j := Journal{Version: 1, ID: id, Commit: run.HeadSHA, Artifact: art.ID, PreviousArtifact: st.Artifact, PreviousCommit: st.Commit, PreviousLast: st.Last, PreviousSource: st.Source, PreviousRelease: st.Release, PreviousPackageSHA: st.PackageSHA, Source: runSource(run), Release: run.Tag, PackageSHA: strings.TrimPrefix(art.Digest, "sha256:"), State: "prepared"}
	var changes []Payload
	for _, f := range ps {
		p, e := guard(root, f.Path)
		if e != nil {
			return e
		}
		b, e := os.ReadFile(p)
		has := e == nil
		if e != nil && !os.IsNotExist(e) {
			return e
		}
		if has && (f.Mode == "preserve" || hash(b) == f.SHA) {
			continue
		}
		ch := Change{Path: f.Path, Existed: has, After: f.SHA}
		if has {
			ch.Before = hash(b)
			if e = writeAtomic(filepath.Join(root, app, "backups", id, "files", filepath.FromSlash(f.Path)), b); e != nil {
				return e
			}
		}
		j.Changes = append(j.Changes, ch)
		changes = append(changes, f)
	}
	if len(changes) == 0 {
		return writeJSON(statePath(root), candidateState(run, art, st.Last))
	}
	// Independent safety snapshot: never overwrite newer saves during rollback.
	for _, dir := range []string{"platoons", "sessione"} {
		src := filepath.Join(root, dir)
		if !exists(src) {
			continue
		}
		var total int64
		e := filepath.WalkDir(src, func(path string, d os.DirEntry, e error) error {
			if e != nil {
				return e
			}
			if e = checkReparse(path); e != nil {
				return e
			}
			if d.IsDir() {
				return nil
			}
			info, e := d.Info()
			if e != nil {
				return e
			}
			if !info.Mode().IsRegular() {
				return fail("Non-regular saved game file: %s", path)
			}
			total += info.Size()
			if total > 128<<20 {
				return errors.New("The save snapshot exceeds 128 MB; make a separate backup before updating")
			}
			rel, e := filepath.Rel(src, path)
			if e != nil {
				return e
			}
			b, e := os.ReadFile(path)
			if e != nil {
				return e
			}
			return writeAtomic(filepath.Join(root, app, "backups", id, "save-snapshot", dir, rel), b)
		})
		if e != nil {
			return e
		}
	}
	if e := writeJSON(journalPath(root, id), j); e != nil {
		return e
	}
	if e := writeAtomic(filepath.Join(root, app, "pending"), []byte(id)); e != nil {
		return e
	}
	for i, f := range changes {
		p, e := guard(root, f.Path)
		if e == nil {
			before, re := os.ReadFile(p)
			ch := j.Changes[i]
			if (ch.Existed && (re != nil || hash(before) != ch.Before)) || (!ch.Existed && !os.IsNotExist(re)) {
				return fail("File changed during installation: %s. Use Recover before continuing.", f.Path)
			}
			e = writeAtomic(p, f.Data)
		}
		if e != nil {
			re := restore(root, id, true)
			return fail("Installation failed: %v. Recovery result: %v", e, re)
		}
	}
	if e := writeJSON(statePath(root), candidateState(run, art, id)); e != nil {
		return fail("Could not save update state; use Recover before continuing: %v", e)
	}
	j.State = "installed"
	if e := writeJSON(journalPath(root, id), j); e != nil {
		return e
	}
	if e := os.Remove(filepath.Join(root, app, "pending")); e != nil {
		return e
	}
	fmt.Println("Backup:", filepath.Join(root, app, "backups", id))
	return nil
}
func gameClosed() error {
	out, e := quietCommand("tasklist.exe", "/FO", "CSV", "/NH").Output()
	if e != nil {
		return errors.New("Unable to check running processes. Close the game and try again")
	}
	s := strings.ToLower(string(out))
	for _, name := range []string{"starshiptroopers.exe", "starshiptroopers.orig.exe", "restta.exe", "fw-engine.exe", "stta.exe", "restta-launcher.exe", "fw-renderer.exe"} {
		if strings.Contains(s, "\""+name+"\"") {
			return fail("Close %s before updating", name)
		}
	}
	return nil
}
