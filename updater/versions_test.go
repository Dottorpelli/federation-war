package main

import (
	"bytes"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net/http"
	"strings"
	"testing"
)

func listedRelease(id int64, tag string) publicRelease {
	return publicRelease{ID: id, Tag: tag, Name: "Federation War " + tag, HTMLURL: canonicalReleaseURL(tag), Published: "2026-12-09T12:00:00Z",
		Assets: []releaseAsset{
			{ID: id * 10, Name: stableDescriptorName, Size: 500, Digest: "sha256:" + strings.Repeat("a", 64), URL: canonicalAssetURL(tag, stableDescriptorName), State: "uploaded"},
			{ID: id*10 + 1, Name: "Federation-War-" + tag + ".zip", Size: 5000, Digest: "sha256:" + strings.Repeat("b", 64), URL: canonicalAssetURL(tag, "Federation-War-"+tag+".zip"), State: "uploaded"},
		}}
}

func jsonResponse(r *http.Request, data any) *http.Response {
	b, _ := json.Marshal(data)
	return &http.Response{StatusCode: 200, Body: io.NopCloser(bytes.NewReader(b)), ContentLength: int64(len(b)), Header: make(http.Header), Request: r}
}

func TestVersionListPaginationNamesOrderAndExclusions(t *testing.T) {
	first := []publicRelease{listedRelease(1, "v0.1.1")}
	for len(first) < 100 {
		draft := listedRelease(int64(100+len(first)), fmt.Sprintf("v0.0.%d", len(first)))
		draft.Draft = true
		first = append(first, draft)
	}
	pre := listedRelease(50, "v0.1.9")
	pre.Prerelease = true
	second := []publicRelease{listedRelease(6, "v0.1.6"), listedRelease(7, "v0.1.7"), listedRelease(2, "v0.1.2"), first[0], pre,
		listedRelease(52, "updater-v3.1.0"), listedRelease(53, "v0.1.10")}
	requests := 0
	c := client()
	c.Transport = testTransport(func(r *http.Request) (*http.Response, error) {
		requests++
		if r.Header.Get("Authorization") != "" || r.Header.Get("Cookie") != "" {
			t.Fatal("Credentials on public request")
		}
		switch r.URL.String() {
		case "https://api.github.com/repos/" + publicRepository + "/releases?per_page=100&page=1":
			return jsonResponse(r, first), nil
		case "https://api.github.com/repos/" + publicRepository + "/releases?per_page=100&page=2":
			return jsonResponse(r, second), nil
		default:
			return nil, fmt.Errorf("Unexpected request %s", r.URL.String())
		}
	})
	got, e := listVersions(c)
	if e != nil {
		t.Fatal(e)
	}
	if len(got) != 5 || requests != 2 {
		t.Fatal(got, requests)
	}
	want := []string{"v0.1.10", "v0.1.7", "v0.1.6", "v0.1.2", "v0.1.1"}
	for i, v := range got {
		if v.Tag != want[i] || v.Local || v.Channel != "public-stable" || v.ID != "release:"+v.Tag {
			t.Fatal(v)
		}
	}
	if got[1].Name != "Veteran Honors" || got[2].Name != "Clear Horizon" || got[3].Name != "Supply Lines" || got[4].Name != "Mobilization" {
		t.Fatal(got)
	}
}

func TestVersionListFailureNeverReturnsPartialHistory(t *testing.T) {
	for _, kind := range []string{"later failure", "duplicate tag", "duplicate ID", "bad asset", "wrong project", "bad JSON"} {
		t.Run(kind, func(t *testing.T) {
			var first []publicRelease
			for i := 1; i <= 100; i++ {
				first = append(first, listedRelease(int64(i), fmt.Sprintf("v0.0.%d", i)))
			}
			second := []publicRelease{listedRelease(101, "v0.1.0")}
			switch kind {
			case "duplicate tag":
				second[0].Tag = first[0].Tag
				second[0].HTMLURL = first[0].HTMLURL
			case "duplicate ID":
				second[0].ID = first[0].ID
			case "bad asset":
				second[0].Assets[0].Digest = ""
			case "wrong project":
				second[0].HTMLURL = "https://github.com/other/project/releases/tag/v0.1.0"
			}
			c := client()
			c.Transport = testTransport(func(r *http.Request) (*http.Response, error) {
				if r.URL.Query().Get("page") == "1" {
					return jsonResponse(r, first), nil
				}
				if kind == "later failure" {
					return nil, errors.New("connection interrupted")
				}
				if kind == "bad JSON" {
					return &http.Response{StatusCode: 200, Body: io.NopCloser(strings.NewReader("broken")), Header: make(http.Header), Request: r}, nil
				}
				return jsonResponse(r, second), nil
			})
			got, e := listVersions(c)
			if e == nil || got != nil {
				t.Fatal("Failed list returned choices", got, e)
			}
		})
	}
}

func TestSelectVersionUsesExactTagAndExistingHashValidation(t *testing.T) {
	for _, kind := range []string{"valid", "wrong returned tag", "draft", "descriptor hash", "wrong descriptor version", "different project asset"} {
		t.Run(kind, func(t *testing.T) {
			f := newReleaseFixture(t)
			switch kind {
			case "wrong returned tag":
				f.release.Tag = "v0.1.6"
			case "draft":
				f.release.Draft = true
			case "descriptor hash":
				f.descriptorBytes = append(f.descriptorBytes, ' ')
			case "wrong descriptor version":
				f.descriptor.Version = "v0.1.6"
				f.sealDescriptor(t)
			case "different project asset":
				f.release.Assets[1].URL = "https://github.com/other/project/releases/download/v0.1.0/Federation-War-v0.1.0.zip"
			}
			calls := 0
			fallback := f.client(t).Transport
			c := client()
			c.Transport = testTransport(func(r *http.Request) (*http.Response, error) {
				if strings.Contains(r.URL.Path, "/releases/latest") {
					t.Fatal("Selected version silently replaced with latest")
				}
				if r.URL.String() == "https://api.github.com/repos/"+publicRepository+"/releases/tags/v0.1.0" {
					calls++
					return jsonResponse(r, f.release), nil
				}
				return fallback.RoundTrip(r)
			})
			run, art, e := selectVersion(c, "v0.1.0")
			if kind == "valid" {
				if e != nil || run.Tag != "v0.1.0" || run.Source != "public-stable" || art.ManifestSHA != f.descriptor.ManifestSHA {
					t.Fatal(run, art, e)
				}
			} else if e == nil {
				t.Fatal("Invalid selected release accepted", kind)
			}
			if calls != 1 {
				t.Fatal(calls)
			}
		})
	}
	c := client()
	c.Transport = testTransport(func(r *http.Request) (*http.Response, error) {
		t.Fatal("Invalid tag made a network request")
		return nil, nil
	})
	for _, tag := range []string{"", "main", "../latest", "v0.1.0?token=bad", "v0.1.4-superseded"} {
		if _, _, e := selectVersion(c, tag); e == nil {
			t.Fatal(tag)
		}
	}
}

func TestVersionCatalogAliasesAndCompatibility(t *testing.T) {
	seen := map[string]bool{}
	for _, v := range knownBuilds {
		if seen[v.Commit] || !commitPattern.MatchString(v.Commit) || !shaPattern.MatchString(v.PackageSHA) || !shaPattern.MatchString(v.ManifestSHA) || v.Size <= 0 || v.Name == "" || (v.PayloadFiles != 109 && v.PayloadFiles != 139 && v.PayloadFiles != 185 && v.PayloadFiles != 189 && v.PayloadFiles != 192) {
			t.Fatal(v)
		}
		seen[v.Commit] = true
		if !strings.Contains(versionDisplay("", v.Commit), v.Name) {
			t.Fatal(v)
		}
		if v.Tag != "" && !strings.Contains(versionDisplay(v.Tag, ""), v.Name) {
			t.Fatal(v)
		}
	}
	locals := knownLocalVersions()
	if len(locals) != 3 || locals[0].Name != "Fleet Command" || locals[1].Name != "Federation Detail" || locals[2].Name != "Planetfall" {
		t.Fatal(locals)
	}
	for _, v := range locals {
		if !v.Local || v.ID != "local:"+v.Commit || v.Tag != "" {
			t.Fatal(v)
		}
	}
	if compareVersions("v0.1.10", "v0.1.6") <= 0 || compareVersions("v999999999999999999999999.0.0", "v2.0.0") <= 0 {
		t.Fatal("Semantic ordering")
	}
	fleet := locals[0].Commit
	old := knownBuilds[0]
	warning := selectionCompatibility(State{Commit: fleet}, Run{HeadSHA: old.Commit, Tag: old.Tag})
	if !strings.Contains(warning, "COMM campaign data") || !strings.Contains(warning, "does not convert") {
		t.Fatal(warning)
	}
	if selectionCompatibility(State{Commit: fleet}, Run{HeadSHA: fleet}) != "" {
		t.Fatal("Same build produced downgrade warning")
	}
	if selectionCompatibility(State{Commit: old.Commit}, Run{HeadSHA: fleet}) != "" {
		t.Fatal("Upgrade produced downgrade warning")
	}
	if !strings.Contains(selectionCompatibility(State{}, Run{Source: "local-package"}), "not a catalog-pinned") {
		t.Fatal("Unverified local source not identified")
	}
}

func TestVeteranHonorsDowngradeWarningsDescribeActualSaveLoss(t *testing.T) {
	const veteran = "384504793c45826e14791a06531e8275a18766d8"
	const fleet = "a91eb2b4b6ba1d2628df791339e9b5380235dfef"
	const clear = "5f3b6256ac42742d7a07b189e405d20ddae2c95a"
	got := selectionCompatibility(State{Commit: veteran}, Run{HeadSHA: fleet})
	if got != veteranLegacyWarning || !strings.Contains(got, "Stormbreaker") || !strings.Contains(got, "drops those new awards") {
		t.Fatal(got)
	}
	got = selectionCompatibility(State{Commit: veteran}, Run{HeadSHA: clear, Tag: "v0.1.6"})
	if !strings.Contains(got, veteranLegacyWarning) || !strings.Contains(got, commLegacyWarning) {
		t.Fatal(got)
	}
	for _, current := range []string{clear, fleet, veteran} {
		if got = selectionCompatibility(State{Commit: current}, Run{HeadSHA: veteran, Tag: "v0.1.7"}); got != "" {
			t.Fatal("Compatible Veteran Honors target warned", got)
		}
	}
}

func TestArsenalDoctrineDowngrade(t *testing.T) {
	const current = "303a64648942070b43743c985192c382b0d4743c"
	const older = "384504793c45826e14791a06531e8275a18766d8"
	if got := selectionCompatibility(State{Commit: current}, Run{HeadSHA: older}); got != arsenalLegacyWarning {
		t.Fatal(got)
	}
	root := makeExistingInstallation(t, false)
	put(t, root, "platoons/arsenal.plt", "[FWDoctrineV1]\nVersion=1\n")
	note, err := installationCompatibility(root, State{}, Run{HeadSHA: older, Source: "public-stable"})
	if err != nil || !strings.Contains(note, arsenalLegacyWarning) {
		t.Fatal(note, err)
	}
	if note, err := installationCompatibility(root, State{}, Run{HeadSHA: current, Source: "public-stable"}); err != nil || note != "" {
		t.Fatal(note, err)
	}
}

func TestG73PublicCoreCompatibility(t *testing.T) {
	const current = "4ed5b655f2b9ad07f5d4b5148a4c7b8ec15c2efb"
	const veteran = "384504793c45826e14791a06531e8275a18766d8"
	v, ok := knownBuild(current)
	if !ok || v.Tag != "v0.1.9" || v.PayloadFiles != 185 || v.SaveFamily != 4 {
		t.Fatal(v)
	}
	if selectionCompatibility(State{Commit: current}, Run{HeadSHA: veteran}) != arsenalLegacyWarning {
		t.Fatal("Expected a save compatibility warning for earlier careers")
	}
	for _, pair := range knownRuntimePairs {
		if pair.Commit == current && shaPattern.MatchString(pair.RuntimeSHA) && shaPattern.MatchString(pair.RendererSHA) {
			return
		}
	}
	t.Fatal("The paired DLL identity is missing")
}

func TestG76PublicCoreCompatibility(t *testing.T) {
	const current = "f523bc0121303c6ccb3ce4c0d1f6ee855a580d62"
	const previous = "4ed5b655f2b9ad07f5d4b5148a4c7b8ec15c2efb"
	v, ok := knownBuild(current)
	if !ok || v.Tag != "v0.1.10" || v.PayloadFiles != 185 || v.SaveFamily != 4 || v.Name != "Operation Steady View" {
		t.Fatal(v)
	}
	if compareVersions(v.Tag, "v0.1.9") <= 0 ||
		selectionCompatibility(State{Commit: previous, Release: "v0.1.9"}, Run{HeadSHA: current, Tag: v.Tag, Source: "public-stable"}) != "" {
		t.Fatal("The stable update should preserve the last save family")
	}
	for _, pair := range knownRuntimePairs {
		if pair.Commit == current && shaPattern.MatchString(pair.RuntimeSHA) && shaPattern.MatchString(pair.RendererSHA) {
			return
		}
	}
	t.Fatal("The paired DLL identity is missing")
}

func TestG82PublicCoreCompatibility(t *testing.T) {
	const current = "d77eefcbd8abf35d0299f5dbc9b9ea762dcef2c5"
	const previous = "f523bc0121303c6ccb3ce4c0d1f6ee855a580d62"
	v, ok := knownBuild(current)
	if !ok || v.Tag != "v0.1.11" || v.PayloadFiles != 189 || v.SaveFamily != 4 || v.Name != "Operation Clear Horizon" {
		t.Fatal(v)
	}
	if compareVersions(v.Tag, "v0.1.10") <= 0 ||
		selectionCompatibility(State{Commit: previous, Release: "v0.1.10"}, Run{HeadSHA: current, Tag: v.Tag, Source: "public-stable"}) != "" {
		t.Fatal("The stable update should preserve the last save family")
	}
	for _, pair := range knownRuntimePairs {
		if pair.Commit == current && shaPattern.MatchString(pair.RuntimeSHA) && shaPattern.MatchString(pair.RendererSHA) {
			return
		}
	}
	t.Fatal("The paired DLL identity is missing")
}

func TestG810PublicCoreCompatibility(t *testing.T) {
	v, ok := knownBuild(serviceCommit)
	if !ok || v.Tag != "v0.1.12" || v.PayloadFiles != 192 || v.SaveFamily != 5 || v.Name != "Operation Service Record" {
		t.Fatal(v)
	}
	if len(reviewedPins(serviceCommit)) != 9 || len(reviewedPins(rendererCommit)) != 6 || reviewedPins("unknown") != nil {
		t.Fatal("Incorrect renderer and medal inventories")
	}
	if selectionCompatibility(State{Commit: serviceCommit}, Run{HeadSHA: rendererCommit}) != serviceLegacyWarning ||
		selectionCompatibility(State{Commit: rendererCommit}, Run{HeadSHA: serviceCommit}) != "" {
		t.Fatal("Incorrect service record downgrade or upgrade warning")
	}
	for _, marker := range []string{"[FWServiceV1]", "[FWSkyMarshalV1]"} {
		root := makeExistingInstallation(t, false)
		put(t, root, "platoons/sg0.plt", marker+"\r\n")
		if note, err := installationCompatibility(root, State{}, Run{HeadSHA: rendererCommit}); err != nil || note != serviceLegacyWarning {
			t.Fatal(marker, note, err)
		}
	}
	for _, pair := range knownRuntimePairs {
		if pair.Commit == serviceCommit && pair.RuntimeSHA == servicePins["stta-re.dll"] && pair.RendererSHA == servicePins["D3D.dll"] {
			return
		}
	}
	t.Fatal("Missing build 158 DLL pair")
}
