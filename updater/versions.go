package main

import (
	"encoding/json"
	"errors"
	"fmt"
	"net/http"
	"sort"
	"strings"
)

// Catalog labels do not rename tags, releases or packages. The pinned digests
// identify the exact reviewed local ZIPs, not arbitrary archives claiming a SHA.
type versionRecord struct {
	Tag, Commit, Name, Summary, PackageSHA, ManifestSHA string
	Size                                                int64
	Order, SaveFamily, PayloadFiles                     int
}

var knownBuilds = []versionRecord{
	{Tag: "v0.1.1", Commit: "de726a18d1116cc018129ae25178f0bac73b7eae", Name: "Mobilization", Summary: "Four squads, four equipment slots and expanded careers.",
		PackageSHA: "698814d69cd323c8a95e0dcbfb6328f3bc7f366b33275252861da7b96459a346", ManifestSHA: "b8971c4a939798c9758d824f4d719c864ecf3677a9379dbaabffd917c96cee34", Size: 5793389, Order: 10, SaveFamily: 1, PayloadFiles: 109},
	{Tag: "v0.1.2", Commit: "79a7e8f0243d66a6e4f65e56b0480c7f9d63ac9d", Name: "Supply Lines", Summary: "More ammunition and reliable briefing selection.",
		PackageSHA: "61a8cd8cdf0c15bb03daababbce8e12e9f1c9411c162ef289a3e7e1978df00c7", ManifestSHA: "31d30a91c3f4a8b88b78ccaf854635a545491255b862d1f5cba03a7e0f0d564a", Size: 5795844, Order: 20, SaveFamily: 1, PayloadFiles: 109},
	{Tag: "v0.1.3", Commit: "a87b64d09eb9047e00c50b367da7381a8cda2c65", Name: "Field Orders", Summary: "Restored Stop and mission keyboard orders.",
		PackageSHA: "a331924fb62168329e832b0879805e95ef77556f53fda2af1c75f2add66def63", ManifestSHA: "4c3a0413fc6cbdea071d0a896c6d0bc634227aa6d6c820b619811c87a233f03d", Size: 5795968, Order: 30, SaveFamily: 1, PayloadFiles: 109},
	{Tag: "v0.1.5", Commit: "edf556983ed42da58f70648ebc5b58ec6528d6d3", Name: "Eagle Eye", Summary: "Sharper menus, icons and rank badges for 4K displays.",
		PackageSHA: "c6af5600a4b85729a522bdc1e1529d2b542aa54837800f1961c8d88d83446204", ManifestSHA: "44f3fb84b976db8ff769dcc7c3efc7fb5e4e2140679fc26f9b9a6b23c793588b", Size: 6769611, Order: 40, SaveFamily: 1, PayloadFiles: 109},
	{Tag: "", Commit: "049d0bcb05f2f9694e8a4f59abd5fa7be0dd282b", Name: "Planetfall", Summary: "Sharper world, unit, effect and briefing textures.",
		PackageSHA: "bb5eb153ba96100c602d846a349ae57e37aaadb4d46489ace32e03a4adca60cc", ManifestSHA: "68e182a9bfe05c02754f530c6ad61b42640312b83a724bfe6b0384c73ac32b29", Size: 6787585, Order: 50, SaveFamily: 1, PayloadFiles: 109},
	{Tag: "v0.1.6", Commit: "5f3b6256ac42742d7a07b189e405d20ddae2c95a", Name: "Clear Horizon", Summary: "Full-resolution missions, sharper world textures and compact HUD.",
		PackageSHA: "5ae70a6505d54c43235ac89fdb07195418911b44dd352df1c518022acfc717fc", ManifestSHA: "a28d18f6eb58bd3ed41533c27c73724f2765767ef1b9d8414ad1f1af43858d3c", Size: 6797020, Order: 60, SaveFamily: 1, PayloadFiles: 109},
	{Tag: "", Commit: "27c783f1b4df5d655ec455648c0943296efd61b4", Name: "Federation Detail", Summary: "Sharper briefing lettering, Federation emblem and equipment miniatures.",
		PackageSHA: "7192b97d27c1b2748c56e6f8b47aa8c892dec8702a295e91650bd6aab2654f18", ManifestSHA: "308d8a6b53d04e87065ecbf0acc7e7ff2def587388c0b7fc20ee2a0fcebdb83f", Size: 6809594, Order: 70, SaveFamily: 1, PayloadFiles: 109},
	{Tag: "", Commit: "a91eb2b4b6ba1d2628df791339e9b5380235dfef", Name: "Fleet Command", Summary: "Commander Fleet Commlink and 70-point Combat Harness Mk II.",
		PackageSHA: "dac0850323b1a8a2248d7f6fd249fe2b8a347ffc56a48dea4b85abfa61132954", ManifestSHA: "7d0e75390990e36d7fc3fdcc29be8ddd483abc1ecc63be28c08a202e35467ffb", Size: 6819545, Order: 80, SaveFamily: 2, PayloadFiles: 109},
	{Tag: "v0.1.7", Commit: "384504793c45826e14791a06531e8275a18766d8", Name: "Veteran Honors", Summary: "Classic medal art, ten veteran awards, commander Fleet Commlink and Harness Mk II.",
		PackageSHA: "33654f4da1e894e77580103db91b6aa726507d397d41d63022718c962604be00", ManifestSHA: "dc9a3bbef2d41dbb09176cb9d0ff4e9d647912f3f2198a6a4ad938996f763351", Size: 7902800, Order: 90, SaveFamily: 3, PayloadFiles: 139},
	{Tag: "v0.1.8", Commit: "303a64648942070b43743c985192c382b0d4743c", Name: "Arsenal & Doctrine", Summary: "Military qualifications, research, new equipment, stronger hordes and advanced dossier.",
		PackageSHA: "42a78c557f369f885fa4f67ad1e533ec01421f11c3ed4877cc697f7d680e2e83", ManifestSHA: "3b66c1ce25999c098f9607e1631d5fd098d88291059b055e3a5f1bcc71b05a9b", Size: 8165592, Order: 100, SaveFamily: 4, PayloadFiles: 185},
	{Tag: "v0.1.9", Commit: "4ed5b655f2b9ad07f5d4b5148a4c7b8ec15c2efb", Name: "Operation Clear Sight", Summary: "Trooper profile tabs, medal tooltips, fullscreen pointer fixes and faster terrain shadows.",
		PackageSHA: "e1792edb343a90b61bc005ed6aaf9e2449ec2a13dc9844d4fbf5b5f9b05e6b30", ManifestSHA: "ce3fc9555743f4edc2a92796b4ef5fcbd65108ede6576b3b2c2e1cc90f8c3199", Size: 8421145, Order: 110, SaveFamily: 4, PayloadFiles: 185},
	{Tag: "v0.1.10", Commit: "f523bc0121303c6ccb3ce4c0d1f6ee855a580d62", Name: "Operation Steady View", Summary: "Stable fullscreen and 4K menus, re-stta display settings and longer projectile flight time.",
		PackageSHA: "029dade7b328f18d00a83a4c2079e0c07d90e4c30d5ffa342f883abe73b68cc8", ManifestSHA: "0e734bc1e2a9d5bb49ae693d5145404f71789084508f8acbc5f9a8a459d102ca", Size: 8425088, Order: 120, SaveFamily: 4, PayloadFiles: 185},
	{Tag: "v0.1.11", Commit: "d77eefcbd8abf35d0299f5dbc9b9ea762dcef2c5", Name: "Operation Clear Horizon", Summary: "D3D11 renderer included by default, full-resolution anti-aliasing on compatible RTX systems and improved engineers.",
		PackageSHA: "ee14119b5a465fa86fbf2e6d0c31ac5ca46d35b0b6ef500014156992682d84b7", ManifestSHA: "35dd313789b78d1bf1e40d76600670074ce4c683a4c1ce7ddae90267d2a6111d", Size: 39284895, Order: 130, SaveFamily: 4, PayloadFiles: 189},
	{Tag: "v0.1.12", Commit: serviceCommit, Name: "Operation Service Record", Summary: "Re-stta 0.3.2, service ribbons, Sky Marshal Commendation, larger swarms and longer pursuit.",
		PackageSHA: "9a82139131c3a179ab68952194ce4c2e7fb864a616c9516361e010e346943d0e", ManifestSHA: "e8eb7454677e3343e7dce6b968dd57803e7213624a1b0fdc54cc8beb1a4bc8a0", Size: 39669564, Order: 140, SaveFamily: 5, PayloadFiles: 192},
	{Tag: "v0.1.13", Commit: hiveCommit, Name: "Operation Hive Surge", Summary: "Faster swarms, wider hive alerts and independent selection and resupply for duplicate equipment.",
		PackageSHA: "9c4e1f1e215f3f4a7208dc349e866c9f7275c0cd3ddba9ad9d9059e9c4a04984", ManifestSHA: "67113a969551b80a28bf6be22d3b7a74ee054e12f0318a62a577a7953635068c", Size: 39675137, Order: 150, SaveFamily: 5, PayloadFiles: 192},
}

type VersionChoice struct {
	ID, Name, Tag, Commit, Channel, Summary, Published string
	Local                                              bool
}

func knownBuild(commit string) (versionRecord, bool) {
	for _, v := range knownBuilds {
		if v.Commit == commit {
			return v, true
		}
	}
	entry, ok := onlineBuild(commit)
	return entry.build, ok
}

func versionIdentity(tag, commit, fallback string) (string, string) {
	if v, ok := knownBuild(commit); ok {
		return v.Name, v.Summary
	}
	for _, v := range knownBuilds {
		if tag != "" && v.Tag == tag {
			return v.Name, v.Summary
		}
	}
	if tag != "" {
		name := strings.Join(strings.Fields(fallback), " ")
		if len(name) > 160 {
			name = ""
		}
		if name == "" || name == tag {
			name = "Federation War"
		}
		if usesCatalog(tag) {
			return name, "Public release. Verify to load the compatibility record for this version."
		}
		return name, "Published legacy re-stta 0.3.1 release."
	}
	return "Local build", "Local package: file integrity is checked; publisher provenance is not independently verified."
}

func versionDisplay(tag, commit string) string {
	if tag == "" && commit == "" {
		return "Version not recorded"
	}
	name, _ := versionIdentity(tag, commit, "")
	if tag != "" {
		return name + " — " + tag
	}
	if len(commit) > 7 {
		commit = commit[:7]
	}
	return name + " — " + commit
}

func knownLocalVersions() []VersionChoice {
	var versions []VersionChoice
	for i := len(knownBuilds) - 1; i >= 0; i-- {
		v := knownBuilds[i]
		if v.Tag != "" {
			continue
		}
		versions = append(versions, VersionChoice{ID: "local:" + v.Commit, Name: v.Name, Commit: v.Commit,
			Channel: "local-verified", Summary: v.Summary, Local: true})
	}
	return versions
}

// Compare canonical semantic version components as decimal strings, so very
// large valid version numbers cannot overflow an integer parser.
func compareVersions(a, b string) int {
	aa, bb := strings.Split(strings.TrimPrefix(a, "v"), "."), strings.Split(strings.TrimPrefix(b, "v"), ".")
	for i := 0; i < 3; i++ {
		if len(aa[i]) < len(bb[i]) {
			return -1
		}
		if len(aa[i]) > len(bb[i]) {
			return 1
		}
		if aa[i] < bb[i] {
			return -1
		}
		if aa[i] > bb[i] {
			return 1
		}
	}
	return 0
}

// A failed later page fails the whole refresh: the UI must not mistake a
// partial history for the complete selectable list. Downloads are deferred
// until a user chooses one exact tag.
func listVersions(c *http.Client) ([]VersionChoice, error) {
	if !repositoryPattern.MatchString(publicRepository) {
		return nil, errors.New("Invalid public repository configured in this updater")
	}
	const pageSize = 100
	const maxPages = 20
	var versions []VersionChoice
	seenTags, seenIDs := map[string]int64{}, map[int64]string{}
	for page := 1; page <= maxPages; page++ {
		address := fmt.Sprintf("https://api.github.com/repos/%s/releases?per_page=%d&page=%d", publicRepository, pageSize, page)
		b, e := get(c, address, 8<<20)
		if e != nil {
			return nil, e
		}
		var releases []publicRelease
		if e = json.Unmarshal(b, &releases); e != nil {
			return nil, fail("Invalid release-list page %d: %v", page, e)
		}
		if len(releases) > pageSize {
			return nil, errors.New("Unexpected release-list page size")
		}
		for _, release := range releases {
			if release.Draft || release.Prerelease || !versionPattern.MatchString(release.Tag) {
				continue
			}
			if e = validateRelease(release); e != nil {
				return nil, fail("Release %s: %v", release.Tag, e)
			}
			if old, found := seenTags[release.Tag]; found {
				if old != release.ID {
					return nil, errors.New("Conflicting public releases share a version tag")
				}
				continue
			}
			if old, found := seenIDs[release.ID]; found && old != release.Tag {
				return nil, errors.New("Conflicting version tags share a release identity")
			}
			if _, e = findReleaseAsset(release, stableDescriptorName, 64<<10); e != nil {
				return nil, e
			}
			if _, e = findReleaseAsset(release, "Federation-War-"+release.Tag+".zip", maxDownload); e != nil {
				return nil, e
			}
			seenTags[release.Tag], seenIDs[release.ID] = release.ID, release.Tag
			name, summary := versionIdentity(release.Tag, "", release.Name)
			versions = append(versions, VersionChoice{ID: "release:" + release.Tag, Name: name, Tag: release.Tag,
				Channel: "public-stable", Summary: summary, Published: release.Published})
		}
		if len(releases) < pageSize {
			sort.Slice(versions, func(i, j int) bool { return compareVersions(versions[i].Tag, versions[j].Tag) > 0 })
			return versions, nil
		}
	}
	return nil, errors.New("The release list exceeded the supported history size; no partial list was selected")
}

func selectVersion(c *http.Client, tag string) (Run, Artifact, error) {
	if !repositoryPattern.MatchString(publicRepository) || len(tag) > 80 || !versionPattern.MatchString(tag) {
		return Run{}, Artifact{}, errors.New("Choose a published vX.Y.Z release from this project")
	}
	b, e := get(c, "https://api.github.com/repos/"+publicRepository+"/releases/tags/"+tag, 4<<20)
	if e != nil {
		return Run{}, Artifact{}, e
	}
	var release publicRelease
	if e = json.Unmarshal(b, &release); e != nil {
		return Run{}, Artifact{}, fail("Invalid public release metadata: %v", e)
	}
	if release.Tag != tag {
		return Run{}, Artifact{}, errors.New("The returned release differs from the selected version")
	}
	return resolveRelease(c, release)
}

const commLegacyWarning = "Fleet Command adds COMM campaign data that this older build does not implement. " +
	"Current saves are preserved and copied to the update backup; the updater does not convert them. " +
	"Use a compatible checkpoint from before Fleet Command when returning to this version."

const veteranLegacyWarning = "Veteran Honors adds ten awards stored in [FWCareerV2]. Saving a campaign in this older build drops those new awards. " +
	"Cumulative awards can be earned again after returning to Veteran Honors; Stormbreaker requires another winning 50-kill sortie. " +
	"Current saves are preserved and backed up, but are not converted. Keep a Veteran Honors campaign checkpoint before playing an older version."

const arsenalLegacyWarning = "Arsenal & Doctrine adds [FWCareerV3], [FWDoctrineV1], [FWArsenalV1] and [FWModulesV1] data. Older runtimes can discard new awards, research and equipment progress. The updater preserves saves but does not convert them. Keep a compatible checkpoint."

const serviceLegacyWarning = "Saving in an earlier build can discard service ribbons and the Sky Marshal tally. Keep a separate campaign checkpoint before downgrading."

func saveFamilyCompatibility(current, target int) string {
	var notes []string
	if current >= 5 && target < 5 {
		notes = append(notes, serviceLegacyWarning)
	}
	if current >= 4 && target < 4 {
		notes = append(notes, arsenalLegacyWarning)
	}
	if current >= 3 && target < 3 {
		notes = append(notes, veteranLegacyWarning)
	}
	if current >= 2 && target < 2 {
		notes = append(notes, commLegacyWarning)
	}
	return strings.Join(notes, "\n\n")
}

func selectionCompatibility(st State, run Run) string {
	if st.Commit != "" && st.Commit == run.HeadSHA {
		return ""
	}
	current, currentKnown := knownBuild(st.Commit)
	target, targetKnown := knownBuild(run.HeadSHA)
	if currentKnown && targetKnown && current.SaveFamily > target.SaveFamily {
		return saveFamilyCompatibility(current.SaveFamily, target.SaveFamily)
	}
	if currentKnown && targetKnown && target.Order < current.Order ||
		versionPattern.MatchString(st.Release) && versionPattern.MatchString(run.Tag) && compareVersions(run.Tag, st.Release) < 0 {
		return "An earlier version is selected. Current saves are preserved and backed up; " +
			"the updater does not convert campaign formats. Keep a checkpoint compatible with the selected build."
	}
	if run.Source == "local-package" {
		return "This local ZIP is not a catalog-pinned build. Its manifest, DLL format and file hashes are checked, " +
			"but these checks do not authenticate its publisher. Install only a package you intended to use."
	}
	return ""
}
