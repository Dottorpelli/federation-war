package main

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestManualRuntimeDetectionUsesBothDLLsWithoutChangingJournal(t *testing.T) {
	root := makeExistingInstallation(t, false)
	runtimeBytes, rendererBytes := []byte("manual native runtime"), []byte("manual renderer")
	fleet := "a91eb2b4b6ba1d2628df791339e9b5380235dfef"
	original := knownRuntimePairs
	knownRuntimePairs = append(append([]runtimePair(nil), original...), runtimePair{fleet, hash(runtimeBytes), hash(rendererBytes)})
	defer func() { knownRuntimePairs = original }()
	prior := State{Artifact: 5, Commit: knownBuilds[0].Commit, Source: "public-stable", Release: knownBuilds[0].Tag, PackageSHA: knownBuilds[0].PackageSHA, Last: "123"}
	if e := writeJSON(statePath(root), prior); e != nil {
		t.Fatal(e)
	}
	before, _ := os.ReadFile(statePath(root))
	put(t, root, "stta-re.dll", string(runtimeBytes))
	put(t, root, "D3D.dll", string(rendererBytes))
	got, e := observedInstalledState(root, prior)
	if e != nil || got.Commit != fleet || got.Source != "manual-runtime" || got.PackageSHA != "" || got.Artifact != 0 || got.Last != prior.Last {
		t.Fatal(got, e)
	}
	after, _ := os.ReadFile(statePath(root))
	if string(after) != string(before) {
		t.Fatal("Observation rewrote journal")
	}
	if !strings.Contains(versionDisplay(got.Release, got.Commit), "Fleet Command") {
		t.Fatal(got)
	}
	run := Run{HeadSHA: fleet, Source: "local-verified"}
	art := Artifact{Digest: "sha256:" + knownBuilds[len(knownBuilds)-1].PackageSHA}
	if installedCandidate(got, run, art) {
		t.Fatal("Two DLLs mistaken for installed complete package")
	}
	// A renderer from another build cannot establish a matching runtime pair.
	put(t, root, "D3D.dll", "different renderer")
	got, e = observedInstalledState(root, State{Commit: fleet, Source: "local-verified", Last: "123"})
	if e != nil || got.Commit != "" || got.Source != "manual-runtime" {
		t.Fatal(got, e)
	}
}

func TestCommCampaignDetectionWorksWithoutAccurateUpdaterState(t *testing.T) {
	root := makeExistingInstallation(t, false)
	old := knownBuilds[0]
	target := Run{HeadSHA: old.Commit, Tag: old.Tag, Source: "public-stable"}
	prior := State{Commit: old.Commit, Release: old.Tag, Source: "public-stable"}
	// The DLLs are intentionally not one of the catalogued pairs: the actual
	// save marker must independently catch a manually installed Comm build.
	put(t, root, "platoons/subfolder/career.PLT", "[FWPlatoonV1]\r\nVersion=1\r\n[FWCommV1]\r\nVersion=1\r\n")
	note, e := installationCompatibility(root, prior, target)
	if e != nil || note != commLegacyWarning {
		t.Fatal(note, e)
	}
	requireFile(t, root, "platoons/subfolder/career.PLT", "[FWPlatoonV1]\r\nVersion=1\r\n[FWCommV1]\r\nVersion=1\r\n")
	unknown := Run{HeadSHA: strings.Repeat("d", 40), Source: "local-package"}
	note, e = installationCompatibility(root, prior, unknown)
	if e != nil || !strings.Contains(note, "Compatibility with this uncatalogued") || !strings.Contains(note, "not a catalog-pinned") {
		t.Fatal(note, e)
	}
	fleet := Run{HeadSHA: "a91eb2b4b6ba1d2628df791339e9b5380235dfef", Source: "local-verified"}
	note, e = installationCompatibility(root, prior, fleet)
	if e != nil || note != "" {
		t.Fatal("Compatible Comm target warned", note, e)
	}
}

func TestCampaignScanIgnoresCommentsAndBoundsInput(t *testing.T) {
	root := makeExistingInstallation(t, false)
	put(t, root, "sessione/career.plt", "; [FWCommV1]\nName=FWCommV1\n[FWEquipmentV1]\n")
	if yes, e := campaignUsesComm(root); e != nil || yes {
		t.Fatal(yes, e)
	}
	put(t, root, "sessione/career.plt", "\ufeff [fwcommv1] \r\nVersion=1\n")
	if yes, e := campaignUsesComm(root); e != nil || !yes {
		t.Fatal(yes, e)
	}
	put(t, root, "sessione/career.plt", strings.Repeat("x", (2<<20)+1))
	if _, e := campaignUsesComm(root); e == nil {
		t.Fatal("Oversized campaign scan accepted")
	}
	if e := os.Remove(filepath.Join(root, "sessione", "career.plt")); e != nil {
		t.Fatal(e)
	}
	if yes, e := campaignUsesComm(root); e != nil || yes {
		t.Fatal(yes, e)
	}
}

func TestVeteranCampaignDetectionWorksWithMissingOrStaleUpdaterState(t *testing.T) {
	root := makeExistingInstallation(t, false)
	const veteran = "384504793c45826e14791a06531e8275a18766d8"
	const fleet = "a91eb2b4b6ba1d2628df791339e9b5380235dfef"
	old := knownBuilds[0]
	contents := "[FWCareerV1]\r\nUnit0=46570001\r\n[FWCareerV2]\r\nUnit0=46800401\r\n"
	put(t, root, "platoons/veteran.plt", contents)
	for _, prior := range []State{{}, {Commit: old.Commit, Release: old.Tag, Source: "public-stable"}} {
		for _, target := range []Run{{HeadSHA: fleet, Source: "local-verified"}, {HeadSHA: old.Commit, Tag: old.Tag, Source: "public-stable"}} {
			note, e := installationCompatibility(root, prior, target)
			if e != nil || note != veteranLegacyWarning {
				t.Fatal("V2 career data not detected independently of journal", note, e)
			}
		}
		if note, e := installationCompatibility(root, prior, Run{HeadSHA: veteran, Tag: "v0.1.7", Source: "public-stable"}); e != nil || note != "" {
			t.Fatal("Compatible veteran target warned", note, e)
		}
	}
	requireFile(t, root, "platoons/veteran.plt", contents)
	put(t, root, "sessione/comm.PLT", "[FWCommV1]\nVersion=1\n")
	note, e := installationCompatibility(root, State{}, Run{HeadSHA: old.Commit, Tag: old.Tag, Source: "public-stable"})
	if e != nil || !strings.Contains(note, veteranLegacyWarning) || !strings.Contains(note, commLegacyWarning) {
		t.Fatal("Features split across campaign roots were not both detected", note, e)
	}
	unknown := Run{HeadSHA: strings.Repeat("d", 40), Source: "local-package"}
	note, e = installationCompatibility(root, State{}, unknown)
	if e != nil || !strings.Contains(note, "[FWCareerV2]") || !strings.Contains(note, "[FWCommV1]") || !strings.Contains(note, "not a catalog-pinned") {
		t.Fatal(note, e)
	}
}

func TestVeteranSaveMarkerRecognitionDoesNotTreatCommentsAsSections(t *testing.T) {
	root := makeExistingInstallation(t, false)
	put(t, root, "sessione/medals.plt", "; [FWCareerV2]\nName=FWCareerV2\n[FWCareerV1]\n")
	if found, e := campaignSaveFeatures(root); e != nil || found.Comm || found.Veteran {
		t.Fatal(found, e)
	}
	put(t, root, "sessione/medals.plt", "\ufeff [fwcareerv2] \r\nUnit0=46800401\n")
	if found, e := campaignSaveFeatures(root); e != nil || found.Comm || !found.Veteran {
		t.Fatal(found, e)
	}
}
