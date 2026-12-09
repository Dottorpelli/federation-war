package main

import (
	"archive/zip"
	"bytes"
	"encoding/json"
	"fmt"
	"io"
	"net/http"
	"sort"
	"strings"
	"testing"
)

func testZIP(t *testing.T, files map[string][]byte) []byte {
	t.Helper()
	var b bytes.Buffer
	z := zip.NewWriter(&b)
	var names []string
	for name := range files {
		names = append(names, name)
	}
	sort.Strings(names)
	for _, name := range names {
		w, e := z.Create(name)
		if e != nil {
			t.Fatal(e)
		}
		if _, e = w.Write(files[name]); e != nil {
			t.Fatal(e)
		}
	}
	if e := z.Close(); e != nil {
		t.Fatal(e)
	}
	return b.Bytes()
}
func testPackage(t *testing.T) (map[string][]byte, Manifest) {
	t.Helper()
	files := map[string][]byte{
		"stta-re.dll":             []byte("new runtime DLL fixture"),
		"D3D.dll":                 []byte("new renderer DLL fixture"),
		"FederationWar/ui.ini":    []byte("[UI]\nScale=150\n"),
		"FederationWar/ranks.ini": []byte("new rank defaults"),
		"FederationWar/medals/00_SealOfReturn_hd.png": []byte("new authored artwork"),
	}
	m := Manifest{Schema: 1, Channel: channel, Commit: strings.Repeat("d", 40)}
	for path, b := range files {
		mode := "replace"
		if path == "FederationWar/ui.ini" {
			mode = "preserve"
		}
		m.Files = append(m.Files, Entry{Path: path, SHA: hash(b), Mode: mode})
	}
	sort.Slice(m.Files, func(i, j int) bool { return m.Files[i].Path < m.Files[j].Path })
	return files, m
}
func sealPackage(t *testing.T, files map[string][]byte, m Manifest) ([]byte, Run, Artifact) {
	t.Helper()
	b, e := json.Marshal(m)
	if e != nil {
		t.Fatal(e)
	}
	files["fw-update.json"] = b
	archive := testZIP(t, files)
	return archive, Run{ID: 81, HeadSHA: m.Commit, Tag: "v0.1.0", HTMLURL: canonicalReleaseURL("v0.1.0")}, Artifact{ID: 101, Name: "Federation-War-v0.1.0.zip", Digest: "sha256:" + hash(archive), Size: int64(len(archive)), DownloadURL: canonicalAssetURL("v0.1.0", "Federation-War-v0.1.0.zip"), ManifestSHA: hash(b)}
}

type releaseFixture struct {
	release         publicRelease
	descriptor      StableDescriptor
	archive         []byte
	descriptorBytes []byte
}

func newReleaseFixture(t *testing.T) releaseFixture {
	t.Helper()
	f, m := testPackage(t)
	archive, run, art := sealPackage(t, f, m)
	d := StableDescriptor{Schema: 1, Channel: "stable", RuntimeChannel: channel, Version: run.Tag, Commit: run.HeadSHA, ManifestSHA: art.ManifestSHA}
	d.Package.Name = art.Name
	d.Package.SHA256 = strings.TrimPrefix(art.Digest, "sha256:")
	d.Package.Size = art.Size
	r := publicRelease{ID: run.ID, Tag: run.Tag, HTMLURL: run.HTMLURL, Published: "2026-12-09T12:00:00Z"}
	r.Assets = []releaseAsset{{ID: 100, Name: stableDescriptorName, URL: canonicalAssetURL(run.Tag, stableDescriptorName), State: "uploaded"}, {ID: art.ID, Name: art.Name, Size: art.Size, Digest: art.Digest, URL: art.DownloadURL, State: "uploaded"}}
	fixture := releaseFixture{release: r, descriptor: d, archive: archive}
	fixture.sealDescriptor(t)
	return fixture
}
func (f *releaseFixture) sealDescriptor(t *testing.T) {
	t.Helper()
	b, e := json.Marshal(f.descriptor)
	if e != nil {
		t.Fatal(e)
	}
	f.descriptorBytes = b
	f.release.Assets[0].Size = int64(len(b))
	f.release.Assets[0].Digest = "sha256:" + hash(b)
}

type testTransport func(*http.Request) (*http.Response, error)

func (f testTransport) RoundTrip(r *http.Request) (*http.Response, error) { return f(r) }
func (f *releaseFixture) client(t *testing.T) *http.Client {
	t.Helper()
	c := client()
	c.Transport = testTransport(func(r *http.Request) (*http.Response, error) {
		if r.Header.Get("Authorization") != "" || r.Header.Get("Cookie") != "" {
			t.Fatal("Public release request included credentials")
		}
		if strings.Contains(r.URL.Path, "/actions/") {
			t.Fatal("Private Actions endpoint used")
		}
		var b []byte
		switch r.URL.String() {
		case "https://api.github.com/repos/" + publicRepository + "/releases/latest":
			b, _ = json.Marshal(f.release)
		case canonicalAssetURL("v0.1.0", stableDescriptorName):
			b = f.descriptorBytes
		case canonicalAssetURL("v0.1.0", "Federation-War-v0.1.0.zip"):
			b = f.archive
		default:
			return nil, fmt.Errorf("Unexpected request: %s", r.URL.String())
		}
		return &http.Response{StatusCode: 200, Body: io.NopCloser(bytes.NewReader(b)), ContentLength: int64(len(b)), Header: make(http.Header), Request: r}, nil
	})
	return c
}
func TestAnonymousStableReleaseEndToEnd(t *testing.T) {
	t.Setenv("GH_TOKEN", "must-never-be-read")
	t.Setenv("GITHUB_TOKEN", "must-never-be-read")
	f := newReleaseFixture(t)
	c := f.client(t)
	r, a, e := latest(c)
	if e != nil {
		t.Fatal(e)
	}
	var progress int64
	b, e := getProgress(c, a.DownloadURL, maxDownload, func(done, total int64) {
		progress = done
		if total != a.Size {
			t.Fatal(total)
		}
	})
	if e != nil {
		t.Fatal(e)
	}
	ps, e := payload(b, r, a)
	if e != nil {
		t.Fatal(e)
	}
	if len(ps) != 5 || progress != a.Size || r.HeadSHA != f.descriptor.Commit {
		t.Fatal("Stable package was not fully validated")
	}
	if installedCandidate(State{Artifact: a.ID, Commit: r.HeadSHA}, r, a) {
		t.Fatal("Private Actions state was confused with a public release")
	}
	if !installedCandidate(candidateState(r, a, ""), r, a) {
		t.Fatal("Public candidate state did not round-trip")
	}
}
func TestStableReleaseRejectsUnpublishedOrMismatchedMetadata(t *testing.T) {
	cases := map[string]func(*releaseFixture){
		"draft":                     func(f *releaseFixture) { f.release.Draft = true },
		"prerelease":                func(f *releaseFixture) { f.release.Prerelease = true },
		"experimental tag":          func(f *releaseFixture) { f.release.Tag = "experimental" },
		"release outside project":   func(f *releaseFixture) { f.release.HTMLURL = "https://github.com/other/project/releases/tag/v0.1.0" },
		"missing descriptor digest": func(f *releaseFixture) { f.release.Assets[0].Digest = "" },
		"descriptor tamper":         func(f *releaseFixture) { f.descriptorBytes = append(f.descriptorBytes, ' ') },
		"wrong channel":             func(f *releaseFixture) { f.descriptor.Channel = "experimental"; f.sealDescriptor(t) },
		"wrong runtime":             func(f *releaseFixture) { f.descriptor.RuntimeChannel = "standalone"; f.sealDescriptor(t) },
		"wrong version":             func(f *releaseFixture) { f.descriptor.Version = "v0.2.0"; f.sealDescriptor(t) },
		"bad commit":                func(f *releaseFixture) { f.descriptor.Commit = "main"; f.sealDescriptor(t) },
		"package hash disagreement": func(f *releaseFixture) { f.descriptor.Package.SHA256 = strings.Repeat("a", 64); f.sealDescriptor(t) },
		"package size disagreement": func(f *releaseFixture) { f.descriptor.Package.Size++; f.sealDescriptor(t) },
		"arbitrary package name":    func(f *releaseFixture) { f.descriptor.Package.Name = "source.zip"; f.sealDescriptor(t) },
		"missing manifest hash":     func(f *releaseFixture) { f.descriptor.ManifestSHA = ""; f.sealDescriptor(t) },
		"missing package digest":    func(f *releaseFixture) { f.release.Assets[1].Digest = "" },
		"external package":          func(f *releaseFixture) { f.release.Assets[1].URL = "https://example.com/package.zip" },
		"different GitHub project": func(f *releaseFixture) {
			f.release.Assets[1].URL = "https://github.com/other/project/releases/download/v0.1.0/Federation-War-v0.1.0.zip"
		},
		"incomplete asset":  func(f *releaseFixture) { f.release.Assets[1].State = "new" },
		"duplicate package": func(f *releaseFixture) { f.release.Assets = append(f.release.Assets, f.release.Assets[1]) },
	}
	for name, modify := range cases {
		t.Run(name, func(t *testing.T) {
			f := newReleaseFixture(t)
			modify(&f)
			if _, _, e := latest(f.client(t)); e == nil {
				t.Fatal("Invalid stable release accepted")
			}
		})
	}
}
func TestPublicDownloadHostsAndLimits(t *testing.T) {
	for _, address := range []string{"http://github.com/a", "https://github.com.evil.example/a", "https://user:pass@github.com/a", "https://api.github.com:443/a", "https://example.com/a", "file:///tmp/archive.zip"} {
		if e := publicURL(address); e == nil {
			t.Fatal("Unsafe URL accepted", address)
		}
	}
	c := client()
	c.Transport = testTransport(func(r *http.Request) (*http.Response, error) {
		return &http.Response{StatusCode: 200, Body: io.NopCloser(strings.NewReader("12345")), ContentLength: -1, Header: make(http.Header), Request: r}, nil
	})
	if _, e := get(c, canonicalAssetURL("v0.1.0", stableDescriptorName), 4); e == nil {
		t.Fatal("Oversized chunked response accepted")
	}
	req, _ := http.NewRequest("GET", "https://release-assets.githubusercontent.com/file", nil)
	req.Header.Set("Authorization", "must-remove")
	req.Header.Set("Cookie", "must-remove")
	if e := c.CheckRedirect(req, nil); e != nil {
		t.Fatal(e)
	}
	if req.Header.Get("Authorization") != "" || req.Header.Get("Cookie") != "" {
		t.Fatal("Redirect retained credentials")
	}
}

func TestPackageRejectsTamperAndManifestAbuse(t *testing.T) {
	for _, kind := range []string{"zip hash", "manifest hash", "file hash", "missing renderer", "wrong commit", "protected path", "wrong preserve mode", "extra unlisted file", "case collision", "traversal"} {
		t.Run(kind, func(t *testing.T) {
			files, m := testPackage(t)
			switch kind {
			case "file hash":
				files["stta-re.dll"] = []byte("tampered runtime")
			case "missing renderer":
				delete(files, "D3D.dll")
				for i, e := range m.Files {
					if e.Path == "D3D.dll" {
						m.Files = append(m.Files[:i], m.Files[i+1:]...)
						break
					}
				}
			case "protected path":
				files["launcher.ini"] = []byte("wrong")
				m.Files = append(m.Files, Entry{"launcher.ini", hash(files["launcher.ini"]), "replace"})
			case "wrong preserve mode":
				for i := range m.Files {
					if m.Files[i].Path == "FederationWar/ui.ini" {
						m.Files[i].Mode = "replace"
					}
				}
			case "extra unlisted file":
				files["README-CAREER.md"] = []byte("not in manifest")
			case "case collision":
				files["STTA-RE.DLL"] = files["stta-re.dll"]
				m.Files = append(m.Files, Entry{"STTA-RE.DLL", hash(files["STTA-RE.DLL"]), "replace"})
			case "traversal":
				files["../stta-re.dll"] = []byte("wrong")
				m.Files = append(m.Files, Entry{"../stta-re.dll", hash(files["../stta-re.dll"]), "replace"})
			}
			b, r, a := sealPackage(t, files, m)
			switch kind {
			case "zip hash":
				b[10] ^= 1
			case "manifest hash":
				a.ManifestSHA = strings.Repeat("a", 64)
			case "wrong commit":
				r.HeadSHA = strings.Repeat("a", 40)
			}
			if _, e := payload(b, r, a); e == nil {
				t.Fatal("Invalid package accepted")
			}
		})
	}
}
