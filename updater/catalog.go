package main

import (
	"encoding/base64"
	"encoding/json"
	"errors"
	"maps"
	"net/http"
	"strings"
	"sync"
)

// The release assets and the reviewed source tag must describe the same
// package. No download URL, install mode or destination is taken from this file.
type catalogRecord struct {
	Schema     int    `json:"schema"`
	Channel    string `json:"channel"`
	Repository string `json:"public_repository"`
	Upstream   string `json:"upstream_version"`
	Version    string `json:"version"`
	Commit     string `json:"runtime_commit"`
	Name       string `json:"name"`
	Manifest   string `json:"manifest_sha256"`
	Files      int    `json:"manifest_entries"`
	Package    struct {
		Name   string `json:"name"`
		SHA256 string `json:"sha256"`
		Size   int64  `json:"size"`
	} `json:"package"`
	DLLs map[string]struct {
		SHA256 string `json:"sha256"`
	} `json:"dlls"`
	Renderer map[string]string `json:"renderer_pins"`
	Catalog  struct {
		Schema     int               `json:"schema"`
		SaveFamily int               `json:"save_family"`
		Summary    string            `json:"summary"`
		Medals     map[string]string `json:"medals"`
	} `json:"updater_catalog"`
}

type catalogEntry struct {
	build versionRecord
	pins  map[string]string
}

// Entries live only in this process. A ZIP or an edited local file cannot
// teach the updater about a new release. Existing identities are immutable.
var online = struct {
	sync.RWMutex
	entries map[string]catalogEntry
}{entries: make(map[string]catalogEntry)}

func usesCatalog(tag string) bool {
	return versionPattern.MatchString(tag) && compareVersions(tag, "v0.1.13") >= 0
}

func onlineBuild(commit string) (catalogEntry, bool) {
	online.RLock()
	defer online.RUnlock()
	entry, ok := online.entries[commit]
	return entry, ok
}

func runtimePairs() []runtimePair {
	online.RLock()
	defer online.RUnlock()
	pairs := append([]runtimePair(nil), knownRuntimePairs...)
	for commit, e := range online.entries {
		pairs = append(pairs, runtimePair{commit, e.pins["stta-re.dll"], e.pins["D3D.dll"]})
	}
	return pairs
}

func loadTaggedBuild(c *http.Client, d StableDescriptor) error {
	if !usesCatalog(d.Version) || !repositoryPattern.MatchString(publicRepository) {
		return errors.New("Invalid release catalog location")
	}
	raw, err := get(c, "https://api.github.com/repos/"+publicRepository+"/contents/release.json?ref="+d.Version, 128<<10)
	if err != nil {
		return err
	}
	var file struct {
		Type, Path, Encoding, Content string
		Size                          int
	}
	if json.Unmarshal(raw, &file) != nil || file.Type != "file" || file.Path != "release.json" ||
		file.Encoding != "base64" || file.Size <= 0 || file.Size > 64<<10 {
		return errors.New("Invalid tagged release record")
	}
	data, err := base64.StdEncoding.DecodeString(file.Content)
	if err != nil || len(data) != file.Size {
		return errors.New("Incomplete tagged release record")
	}
	return registerBuild(data, d)
}

func registerBuild(data []byte, d StableDescriptor) error {
	var r catalogRecord
	if json.Unmarshal(data, &r) != nil || !usesCatalog(d.Version) || r.Schema != 1 ||
		r.Channel != "stable" || r.Repository != "https://github.com/"+publicRepository ||
		r.Version != d.Version || r.Commit != d.Commit || !commitPattern.MatchString(r.Commit) ||
		r.Manifest != d.ManifestSHA || !shaPattern.MatchString(r.Manifest) || r.Package != d.Package ||
		r.Package.Name != "Federation-War-"+r.Version+".zip" || !shaPattern.MatchString(r.Package.SHA256) ||
		r.Package.Size <= 0 || r.Package.Size > maxDownload {
		return errors.New("The tagged source and the selected package disagree")
	}
	if r.Catalog.Schema != 1 || r.Catalog.SaveFamily != 5 || r.Upstream != "0.3.2" ||
		r.Files != 192 || len(r.DLLs) != 2 || len(r.Renderer) != 4 || len(r.Catalog.Medals) != 3 {
		return errors.New("This package format requires a newer FW Updater. See the public release page")
	}
	pins := make(map[string]string, len(hivePins))
	for path := range hivePins {
		var digest string
		switch {
		case strings.HasPrefix(path, "FederationWar/Renderer/"):
			digest = r.Renderer[path]
		case strings.HasPrefix(path, "FederationWar/medals/"):
			digest = r.Catalog.Medals[path]
		default:
			digest = r.DLLs[path].SHA256
		}
		if !shaPattern.MatchString(digest) {
			return fail("Missing or invalid release digest for %s", path)
		}
		pins[path] = digest
	}
	for _, s := range []string{r.Name, r.Catalog.Summary} {
		if s == "" || len(s) > 240 || s != strings.Join(strings.Fields(s), " ") || strings.ContainsRune(s, 0) {
			return errors.New("Invalid release label")
		}
	}
	v := versionRecord{Tag: r.Version, Commit: r.Commit, Name: r.Name, Summary: r.Catalog.Summary,
		PackageSHA: r.Package.SHA256, ManifestSHA: r.Manifest, Size: r.Package.Size,
		Order: 160, SaveFamily: r.Catalog.SaveFamily, PayloadFiles: r.Files}
	conflict := errors.New("The catalog conflicts with an existing build identity")
	for _, old := range knownBuilds {
		if old.Tag == v.Tag || old.Commit == v.Commit {
			v.Order = old.Order
			if old != v || !maps.Equal(reviewedPins(old.Commit), pins) {
				return conflict
			}
			return nil
		}
	}
	online.Lock()
	defer online.Unlock()
	for _, old := range online.entries {
		if old.build.Tag == v.Tag || old.build.Commit == v.Commit {
			if old.build != v || !maps.Equal(old.pins, pins) {
				return conflict
			}
			return nil
		}
	}
	online.entries[v.Commit] = catalogEntry{v, pins}
	return nil
}
