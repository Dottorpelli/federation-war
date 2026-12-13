package main

import (
	"encoding/base64"
	"encoding/json"
	"fmt"
	"maps"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// A publisher can validate the next compatible ZIP without changing Go code.
// The production program only loads this record from the selected public tag.
func TestMain(m *testing.M) {
	// The launcher test runs a child process from the sample game directory.
	if os.Getenv("FW_PUBLIC_PACKAGE") != "" && filepath.Base(os.Args[0]) != displayLauncher {
		var d StableDescriptor
		raw, err := os.ReadFile("../fw-stable.json")
		if err != nil || decodeJSON(raw, &d) != nil {
			panic("missing public descriptor")
		}
		if usesCatalog(d.Version) {
			data, err := os.ReadFile("../release.json")
			if err != nil {
				panic(err)
			}
			if err := registerBuild(data, d); err != nil {
				panic(err)
			}
		}
	}
	os.Exit(m.Run())
}

func TestFutureStableCatalog(t *testing.T) {
	const tag = "v12.34.56"
	commit := strings.Repeat("a", 40)
	f := newReleaseFixture(t)
	f.release = listedRelease(110, tag)
	d := &f.descriptor
	d.Commit, d.Version = commit, tag
	d.Package.Name = f.release.Assets[1].Name
	f.release.Assets[1].Digest = "sha256:" + d.Package.SHA256
	f.release.Assets[1].Size = d.Package.Size
	f.sealDescriptor(t)
	r := catalogRecord{Schema: 1, Channel: "stable", Repository: "https://github.com/" + publicRepository,
		Upstream: "0.3.2", Version: tag, Commit: commit, Manifest: d.ManifestSHA, Name: "Next build",
		Files: 192, Package: d.Package, Renderer: map[string]string{}}
	r.Catalog.Schema, r.Catalog.SaveFamily, r.Catalog.Summary = 1, 5, "A future public version."
	r.Catalog.Medals = map[string]string{}
	r.DLLs = make(map[string]struct{ SHA256 string `json:"sha256"` })
	for path := range hivePins {
		digest := hash([]byte("next " + path))
		switch {
		case strings.HasSuffix(path, ".dll") && !strings.Contains(path, "/"):
			dll := r.DLLs[path]
			dll.SHA256 = digest
			r.DLLs[path] = dll
		case strings.Contains(path, "/medals/"):
			r.Catalog.Medals[path] = digest
		default:
			r.Renderer[path] = digest
		}
	}
	if _, found := knownBuild(commit); found {
		t.Fatal("future build must start unknown")
	}
	defer func() {
		online.Lock()
		delete(online.entries, commit)
		online.Unlock()
	}()
	c := client()
	api := "https://api.github.com/repos/" + publicRepository
	c.Transport = testTransport(func(req *http.Request) (*http.Response, error) {
		switch req.URL.String() {
		case api + "/releases/tags/" + tag:
			return jsonResponse(req, f.release), nil
		case canonicalAssetURL(tag, stableDescriptorName):
			return jsonResponse(req, d), nil
		case api + "/contents/release.json?ref=" + tag:
			raw, _ := json.Marshal(r)
			return jsonResponse(req, map[string]any{"type": "file", "path": "release.json", "size": len(raw),
				"encoding": "base64", "content": base64.StdEncoding.EncodeToString(raw)}), nil
		}
		return nil, fmt.Errorf("unexpected request %s", req.URL)
	})
	valid := r
	for _, mutate := range []func(){
		func() { r.Version = "v12.34.57" },
		func() { r.Repository += "/other" },
		func() { r.Catalog.SaveFamily++ },
		func() { r.Catalog.Schema++ },
		func() { r.Package.Size++ },
		func() { r.Manifest = strings.Repeat("1", 64) },
		func() { r.Files-- },
		func() { r.DLLs = nil },
		func() { r.Renderer = nil },
		func() { r.Catalog.Medals = nil },
		func() { r.Renderer = maps.Clone(r.Renderer); r.Renderer["other"] = hash(nil) },
	} {
		mutate()
		if _, _, err := selectVersion(c, tag); err == nil || reviewedPins(commit) != nil {
			t.Fatal("inconsistent record accepted")
		}
		r = valid
	}
	for i := 0; i < 2; i++ {
		run, a, err := selectVersion(c, tag)
		if err != nil || run.Name != r.Name || run.HeadSHA != commit || len(reviewedPins(commit)) != 9 {
			t.Fatal(run, err)
		}
		if _, err := payload(f.archive, run, a); err == nil {
			t.Fatal("incompatible archive accepted")
		}
	}
	r.Name = "Conflicting revision"
	if _, _, err := selectVersion(c, tag); err == nil {
		t.Fatal("catalog identity changed")
	}
}

func TestActualStableUpgradeFrom158(t *testing.T) {
	path := os.Getenv("FW_PUBLIC_PACKAGE")
	if path == "" {
		t.Skip("requires staged package")
	}
	noGameRunning(t)
	root := makeExistingInstallation(t, false)
	put(t, root, "platoons/sg0.plt", "campaign")
	put(t, root, "FederationWar/enemies.ini", "personal settings")
	old, err := get(client(), canonicalAssetURL("v0.1.12", "Federation-War-v0.1.12.zip"), maxDownload)
	if err != nil {
		t.Fatal(err)
	}
	prev, art, files, err := localPackageBytes(old, "Federation-War-v0.1.12.zip")
	if err != nil || prev.HeadSHA != serviceCommit || prev.Source != "local-verified" {
		t.Fatal(prev, err)
	}
	if err = install(root, files, prev, art, State{}); err != nil {
		t.Fatal(err)
	}
	before, err := readState(root)
	if err != nil || before.Commit != serviceCommit {
		t.Fatal(before, err)
	}
	next, a, ps, err := readLocalPackage(path)
	if err != nil || next.Source != "local-verified" || !usesCatalog(next.Tag) {
		t.Fatal(next, err)
	}
	if err = install(root, ps, next, a, before); err != nil {
		t.Fatal(err)
	}
	after, err := readState(root)
	if err != nil || after.Commit != next.HeadSHA || after.Last == before.Last {
		t.Fatal(after, err)
	}
	check := func(commit string) {
		t.Helper()
		st, err := observedInstalledState(root, State{})
		if err != nil || st.Commit != commit {
			t.Fatal(st, err)
		}
		requireFile(t, root, "platoons/sg0.plt", "campaign")
		requireFile(t, root, "FederationWar/enemies.ini", "personal settings")
	}
	check(next.HeadSHA)
	// Mirror rollbackAction, which records an in-progress restore before applying it.
	if err = writeAtomic(filepath.Join(root, app, "pending"), []byte(after.Last)); err != nil {
		t.Fatal(err)
	}
	if err = restore(root, after.Last, false); err != nil {
		t.Fatal(err)
	}
	check(serviceCommit)
	if id, err := pending(root); err != nil || id != "" {
		t.Fatal("pending rollback", id, err)
	}
	if restored, err := readState(root); err != nil || restored != before {
		t.Fatal("state after rollback", restored, err)
	}
	t.Log("Verified 158 ->", next.Tag, "-> 158 with saved campaign and settings")
}
