package main

import (
	"bytes"
	"crypto/sha256"
	"encoding/hex"
	"errors"
	"io"
	"io/fs"
	"os"
	"path/filepath"
	"strings"
)

// Paired hashes from the reviewed cumulative ZIPs. Matching only one DLL is
// insufficient. Detection is observational: it never changes the journal or
// claims that the rest of a package has been installed.
type runtimePair struct{ Commit, RuntimeSHA, RendererSHA string }

var knownRuntimePairs = []runtimePair{
	{hiveCommit, hivePins["stta-re.dll"], hivePins["D3D.dll"]},
	{serviceCommit, "6dd5abd4b242289a1b2700a404c719d9f6edc63a9c023e9b130edbc95423edc1", "eb3c2256a9b417cc986ea6cf7ab3c66086a0c01b14a75fdef27cddf74dbe0747"},
	{"d77eefcbd8abf35d0299f5dbc9b9ea762dcef2c5", "6467a69967b71d3f8fa97cb0635967b3cb8b00c138b77cf4e43f55a59b84c489", "4f4a648b4d66916f590a5ac37dfc0db15adfeec6d3fc6a0cc33dfda368ca8adc"},
	{"f523bc0121303c6ccb3ce4c0d1f6ee855a580d62", "2193451a847aa5a30b552f4b607d8c2097c7d51b84ceaa4a1d8414cabff02bd9", "3072676eabfcbcef55b30c47a4a9056c9f5a725f574abe754e7f3fe94f99a4e7"},
	{"4ed5b655f2b9ad07f5d4b5148a4c7b8ec15c2efb", "533aea5ca85772fa257c9eed67dfe2ea619ba8de7a46c73ee50f711fbed3149d", "c48a7b659ca18c8c89dcc61b2f81ed9f5f70cf1c54014f5e993b3b828df3c3c5"},
	{"303a64648942070b43743c985192c382b0d4743c", "dfe788b9fc8ff8664da12444343d4c612c3e6cd1228605c3d59f13e8154296ae", "656cc7beeb5b8cbe6fd7f475d923b011cb1019d14d50a5895a3397c6ce9fe450"},
	{"5f3b6256ac42742d7a07b189e405d20ddae2c95a", "f6521ae77104d1fb1da19a4c214fbcfdb4a004a7a94433187d7f2a48eb55ea4f", "6788e543435771110bcfbc1ba55c647b992547fb0f5001d0c7c4844cdbb5116a"},
	{"27c783f1b4df5d655ec455648c0943296efd61b4", "6195a4e129a6d10dbca8c5ad8ddba863bfa575cf82e96f41c21fbef59209a68d", "c4e58b0e6622c3c80b42c583a4d0383381f0de7fceeea2c1f632406a221165e9"},
	{"a91eb2b4b6ba1d2628df791339e9b5380235dfef", "ed89999d63cbe34063dea7c66bcdbd8c7dbfb359166800ad54886cce94c82dbe", "3e9bb3eb351816f3b757bee01cfba4dcba30467eda5a6e852ba5997b56aced35"},
	{"384504793c45826e14791a06531e8275a18766d8", "1cffcbabad7bc1b8ba7303c2b4000432641a5d5094ca75a7a01312942c237932", "20aedebb7a64923ab1010d7ed9d3d8605605295e80fd9fdb62418941ba28e4d7"},
}

func installedDLLHash(root, name string) (string, error) {
	path := filepath.Join(root, name)
	if e := checkPathComponents(path); e != nil {
		return "", e
	}
	f, e := os.Open(path)
	if e != nil {
		return "", e
	}
	defer f.Close()
	info, e := f.Stat()
	if e != nil {
		return "", e
	}
	const limit int64 = 64 << 20
	if !info.Mode().IsRegular() || info.Size() <= 0 || info.Size() > limit {
		return "", errors.New("Installed DLL cannot be identified within the supported size limit")
	}
	digest := sha256.New()
	size, e := io.Copy(digest, io.LimitReader(f, limit+1))
	if e != nil {
		return "", e
	}
	if size != info.Size() {
		return "", errors.New("Installed DLL changed during identification")
	}
	return hex.EncodeToString(digest.Sum(nil)), nil
}

func observedInstalledState(root string, st State) (State, error) {
	runtimeHash, e := installedDLLHash(root, "stta-re.dll")
	if e != nil {
		return st, e
	}
	rendererHash, e := installedDLLHash(root, "D3D.dll")
	if e != nil {
		return st, e
	}
	recordedPairKnown := false
	for _, pair := range runtimePairs() {
		if pair.Commit == st.Commit {
			recordedPairKnown = true
		}
		if pair.RuntimeSHA != runtimeHash || pair.RendererSHA != rendererHash {
			continue
		}
		if st.Commit == pair.Commit {
			return st, nil
		}
		observed := State{Commit: pair.Commit, Last: st.Last, Source: "manual-runtime"}
		if build, ok := knownBuild(pair.Commit); ok {
			observed.Release = build.Tag
		}
		return observed, nil
	}
	if recordedPairKnown {
		return State{Last: st.Last, Source: "manual-runtime"}, nil
	}
	return st, nil
}

type campaignFeatures struct{ Comm, Veteran, Arsenal, Service bool }

// Scan only campaign .plt files in the existing save roots. Limits bound both
// traversal and read work, and linked paths are rejected just as in snapshots.
// Both markers are found in one bounded pass, independently of updater state.
func campaignSaveFeatures(root string) (campaignFeatures, error) {
	const maxEntries = 4096
	const maxFile int64 = 2 << 20
	const maxTotal int64 = 64 << 20
	count := 0
	var total int64
	found := campaignFeatures{}
	foundMarkers := errors.New("Campaign feature markers found")
	for _, directory := range []string{"platoons", "sessione"} {
		saveRoot := filepath.Join(root, directory)
		if e := checkPathComponents(saveRoot); e != nil {
			return campaignFeatures{}, e
		}
		info, e := os.Stat(saveRoot)
		if os.IsNotExist(e) {
			continue
		} else if e != nil {
			return campaignFeatures{}, e
		}
		if !info.IsDir() {
			return campaignFeatures{}, errors.New("Campaign save root is not a directory")
		}
		e = filepath.WalkDir(saveRoot, func(path string, d fs.DirEntry, walkError error) error {
			if walkError != nil {
				return walkError
			}
			count++
			if count > maxEntries {
				return errors.New("Campaign compatibility scan exceeds 4096 entries")
			}
			if e := checkReparse(path); e != nil {
				return e
			}
			if d.IsDir() || !strings.EqualFold(filepath.Ext(path), ".plt") {
				return nil
			}
			info, e := d.Info()
			if e != nil {
				return e
			}
			if !info.Mode().IsRegular() || info.Size() < 0 || info.Size() > maxFile || info.Size() > maxTotal-total {
				return errors.New("Campaign compatibility scan exceeds its read limits")
			}
			total += info.Size()
			f, e := os.Open(path)
			if e != nil {
				return e
			}
			data, e := io.ReadAll(io.LimitReader(f, maxFile+1))
			closeError := f.Close()
			if e != nil {
				return e
			}
			if closeError != nil {
				return closeError
			}
			if int64(len(data)) != info.Size() {
				return errors.New("Campaign changed during compatibility scan")
			}
			for _, line := range bytes.Split(data, []byte{'\n'}) {
				line = bytes.TrimPrefix(bytes.TrimSpace(line), []byte{0xef, 0xbb, 0xbf})
				if bytes.EqualFold(bytes.TrimSpace(line), []byte("[FWCommV1]")) {
					found.Comm = true
				}
				if bytes.EqualFold(bytes.TrimSpace(line), []byte("[FWCareerV2]")) {
					found.Veteran = true
				}
				for _, marker := range []string{"[FWCareerV3]", "[FWDoctrineV1]", "[FWArsenalV1]", "[FWModulesV1]"} {
					if bytes.EqualFold(bytes.TrimSpace(line), []byte(marker)) {
						found.Arsenal = true
					}
				}
				if bytes.EqualFold(line, []byte("[FWServiceV1]")) || bytes.EqualFold(line, []byte("[FWSkyMarshalV1]")) {
					found.Service = true
				}
				if found.Comm && found.Veteran && found.Arsenal && found.Service {
					return foundMarkers
				}
			}
			return nil
		})
		if errors.Is(e, foundMarkers) {
			return found, nil
		}
		if e != nil {
			return campaignFeatures{}, e
		}
	}
	return found, nil
}

func campaignUsesComm(root string) (bool, error) {
	features, e := campaignSaveFeatures(root)
	return features.Comm, e
}

func installationCompatibility(root string, st State, run Run) (string, error) {
	observed, e := observedInstalledState(root, st)
	if e != nil {
		return "", e
	}
	note := selectionCompatibility(observed, run)
	target, known := knownBuild(run.HeadSHA)
	if known && target.SaveFamily >= 5 {
		return note, nil
	}
	features, e := campaignSaveFeatures(root)
	if e != nil {
		return "", e
	}
	if features.Comm || features.Veteran || features.Arsenal || features.Service {
		if known {
			if observedBuild, ok := knownBuild(observed.Commit); ok {
				features.Comm = features.Comm || observedBuild.SaveFamily >= 2
				features.Veteran = features.Veteran || observedBuild.SaveFamily >= 3
				features.Service = features.Service || observedBuild.SaveFamily >= 5
				features.Arsenal = features.Arsenal || observedBuild.SaveFamily >= 4
			}
			var warnings []string
			if features.Service && target.SaveFamily < 5 {
				warnings = append(warnings, serviceLegacyWarning)
			}
			if features.Arsenal && target.SaveFamily < 4 {
				warnings = append(warnings, arsenalLegacyWarning)
			}
			if features.Veteran && target.SaveFamily < 3 {
				warnings = append(warnings, veteranLegacyWarning)
			}
			if features.Comm && target.SaveFamily < 2 {
				warnings = append(warnings, commLegacyWarning)
			}
			if len(warnings) != 0 {
				return strings.Join(warnings, "\n\n"), nil
			}
			return note, nil
		}
		var markers []string
		if features.Service {
			markers = append(markers, "service ribbons or Sky Marshal")
		}
		if features.Arsenal {
			markers = append(markers, "Arsenal & Doctrine")
		}
		if features.Comm {
			markers = append(markers, "[FWCommV1]")
		}
		if features.Veteran {
			markers = append(markers, "[FWCareerV2]")
		}
		warning := "Existing campaigns contain " + strings.Join(markers, " and ") + " data. Compatibility with this uncatalogued local build is unknown; " +
			"the updater preserves saves but does not convert them. Keep a compatible campaign checkpoint."
		if note != "" {
			warning += "\n\n" + note
		}
		return warning, nil
	}
	return note, nil
}
