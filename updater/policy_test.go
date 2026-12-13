package main

import (
	"archive/zip"
	"encoding/json"
	"os"
	"path/filepath"
	"testing"
)

func TestStablePolicyModesAndScope(t *testing.T) {
	for _, tc := range []struct{ path, mode string }{
		{"stta-re.dll", "replace"}, {"D3D.dll", "replace"},
		{"FederationWar/progression.ini", "replace"}, {"FederationWar/ranks.ini", "replace"},
		{"FederationWar/ui.ini", "preserve"}, {"FederationWar/medals.ini", "preserve"},
		{"FederationWar/enemies.ini", "preserve"}, {"FederationWar/visuals.ini", "preserve"},
		{"FederationWar/medals/00_SealOfReturn_hd_l.ppm", "replace"},
		{"FederationWar/medals/09_SectionLeader_hd.png", "replace"},
		{"FederationWar/medals/10_ArachnidReaper_hd.png", "replace"},
		{"FederationWar/medals/17_Stormbreaker_hd.ppm", "replace"},
		{"FederationWar/medals/19_FederationParagon_hd_l.ppm", "replace"},
		{"arsenal-doctrine.md", "replace"},
		{"federationwar/medals/classic-v3/00_sealofreturn_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/00_sealofreturn_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/00_sealofreturn_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/01_flintneedle_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/01_flintneedle_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/01_flintneedle_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/02_watchorbit_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/02_watchorbit_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/02_watchorbit_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/03_copperbreach_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/03_copperbreach_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/03_copperbreach_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/04_blackmeridian_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/04_blackmeridian_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/04_blackmeridian_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/05_bughousei_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/05_bughousei_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/05_bughousei_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/06_klendathuservice_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/06_klendathuservice_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/06_klendathuservice_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/07_assaultqualified_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/07_assaultqualified_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/07_assaultqualified_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/08_fieldendurance_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/08_fieldendurance_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/08_fieldendurance_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/09_sectionleader_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/09_sectionleader_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/09_sectionleader_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/10_arachnidreaper_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/10_arachnidreaper_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/10_arachnidreaper_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/11_exterminationcross_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/11_exterminationcross_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/11_exterminationcross_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/12_veteranstar_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/12_veteranstar_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/12_veteranstar_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/13_masterofarms_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/13_masterofarms_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/13_masterofarms_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/14_livinglegend_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/14_livinglegend_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/14_livinglegend_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/15_ironvanguard_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/15_ironvanguard_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/15_ironvanguard_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/16_campaignlaureate_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/16_campaignlaureate_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/16_campaignlaureate_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/17_stormbreaker_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/17_stormbreaker_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/17_stormbreaker_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/18_steelguardian_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/18_steelguardian_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/18_steelguardian_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/19_federationparagon_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/19_federationparagon_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/19_federationparagon_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/20_scourgeofhive_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/20_scourgeofhive_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/20_scourgeofhive_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/21_eternalwatch_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/21_eternalwatch_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/21_eternalwatch_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/22_bastionterra_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/22_bastionterra_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/22_bastionterra_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/23_spearhead_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/23_spearhead_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/23_spearhead_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/24_klendathucross_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/24_klendathucross_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/24_klendathucross_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/25_fieldengineer_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/25_fieldengineer_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/25_fieldengineer_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/26_combatmedic_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/26_combatmedic_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/26_combatmedic_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/27_fieldengineerii_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/27_fieldengineerii_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/27_fieldengineerii_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/28_combatmedicii_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/28_combatmedicii_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/28_combatmedicii_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/29_fieldengineeriii_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/29_fieldengineeriii_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/29_fieldengineeriii_v3_hd_l.ppm", "replace"},
		{"federationwar/medals/classic-v3/30_combatmediciii_v3_hd.png", "replace"},
		{"federationwar/medals/classic-v3/30_combatmediciii_v3_hd.ppm", "replace"},
		{"federationwar/medals/classic-v3/30_combatmediciii_v3_hd_l.ppm", "replace"},
		{"federationwar/modules/emergency_trauma.png", "replace"},
		{"federationwar/modules/emergency_trauma.ppm", "replace"},
		{"federationwar/modules/emergency_trauma_l.ppm", "replace"},
		{"federationwar/modules/powered_mobility.png", "replace"},
		{"federationwar/modules/powered_mobility.ppm", "replace"},
		{"federationwar/modules/powered_mobility_l.ppm", "replace"},
		{"federationwar/modules/reactive_armor.png", "replace"},
		{"federationwar/modules/reactive_armor.ppm", "replace"},
		{"federationwar/modules/reactive_armor_l.ppm", "replace"},
		{"federationwar/modules/tactical_uplink.png", "replace"},
		{"federationwar/modules/tactical_uplink.ppm", "replace"},
		{"federationwar/modules/tactical_uplink_l.ppm", "replace"},
		{"FederationWar/ranks/grade00_v5.ppm", "replace"},
		{"FederationWar/ranks/grade14_v5_hd.png", "replace"},
		{"FederationWar/ranks/grade00_v6.ppm", "replace"},
		{"FederationWar/ranks/grade14_v6_hd.png", "replace"},
		{"RE-STTA-NOTICE.txt", "replace"}, {"SHA256.txt", "replace"},
	} {
		if err := validateStablePayloadPath(tc.path, tc.mode); err != nil {
			t.Fatalf("Expected reviewed payload %s: %v", tc.path, err)
		}
		other := "preserve"
		if tc.mode == "preserve" {
			other = "replace"
		}
		if err := validateStablePayloadPath(tc.path, other); err == nil {
			t.Fatalf("Changed preservation policy accepted for %s", tc.path)
		}
	}
	for _, path := range []string{
		"D3D_orig.dll", "D3D.dll.original", "stta-d3d-image.bin", "stta-image.bin",
		"StarshipTroopers.exe", "StarshipTroopers.orig.exe", "stta.exe", "restta-launcher.exe",
		"launcher.ini", "restta.ini", "platoons/sg0.plt", "sessione/career.fw", "portraits/player.png",
		"units/st_db_attr.txt", "missions/c1m2/bh_1.txt", "fonts/fonts_eng.b2d",
		".fw-updater/state.json", ".fw-updater/backups/journal.json", "sttafix-backup/files.txt",
		"payload.exe", "helper.dll", "install.ps1", "FederationWar/medals/payload.exe",
		"FederationWar/medals/10_Unreviewed_hd.png", "FederationWar/medals/20_Unreviewed_hd.png",
		"FederationWar/medals/19_FederationParagon.png", "FederationWar/medals/10_ArachnidReaper_hd.png.exe",
		"FederationWar/medals/classic-v3/V00_BadgeOfValorKlendathu_v3_hd.png",
		"FederationWar/modules/unreviewed.ppm",
		"FederationWar/modules/tactical_uplink.exe",
		"FederationWar/ranks/grade15_v5.png",
		"FederationWar/ranks/grade00_v7.ppm", "FederationWar/ranks/grade15_v6.png",
		"FederationWar/ranks/grade00_v6.png.exe", "FederationWar/ranks/grade00_v5.png.exe",
		"FederationWar/cache/hud-fonts/generated.bmp", "fw-update.json", "README.md",
		"../stta-re.dll", "/stta-re.dll", "C:/stta-re.dll", "FederationWar\\ui.ini",
		"FederationWar/../stta-re.dll", "stta-re.dll:alternate", "stta-re.dll.",
	} {
		for _, mode := range []string{"replace", "preserve"} {
			if err := validateStablePayloadPath(path, mode); err == nil {
				t.Fatalf("Unreviewed or protected path accepted: %s", path)
			}
		}
	}
}

// When supplied by the release audit, check the exact precompiled package,
// rather than regenerating a fixture from the policy under test.
func TestStablePolicyRealPackage(t *testing.T) {
	packagePath := os.Getenv("FW_PUBLIC_PACKAGE")
	if packagePath == "" {
		t.Skip("FW_PUBLIC_PACKAGE not supplied")
	}
	archive, err := zip.OpenReader(packagePath)
	if err != nil {
		t.Fatal(err)
	}
	defer archive.Close()
	for _, file := range archive.File {
		if file.Name != "fw-update.json" {
			continue
		}
		reader, err := file.Open()
		if err != nil {
			t.Fatal(err)
		}
		var manifest struct {
			Files []struct{ Path, Mode string }
		}
		err = json.NewDecoder(reader).Decode(&manifest)
		reader.Close()
		if err != nil {
			t.Fatal(err)
		}
		if len(manifest.Files) == 0 {
			t.Fatal("Actual release manifest has no files")
		}
		for _, entry := range manifest.Files {
			if err := validateStablePayloadPath(entry.Path, entry.Mode); err != nil {
				t.Fatal(err)
			}
		}
		return
	}
	t.Fatal("Actual release has no fw-update.json")
}

func makeExistingInstallation(t *testing.T, imageMode bool) string {
	t.Helper()
	root := t.TempDir()
	files := []string{"StarshipTroopers.exe", "stta-re.dll", "D3D.dll", "units/st_db_attr.txt", "missions/c1m1/fixture.txt"}
	if imageMode {
		files = append(files, "stta-d3d-image.bin")
	} else {
		files = append(files, "D3D_orig.dll")
	}
	for _, rel := range files {
		path := filepath.Join(root, filepath.FromSlash(rel))
		if err := os.MkdirAll(filepath.Dir(path), 0755); err != nil {
			t.Fatal(err)
		}
		if err := os.WriteFile(path, []byte("nonempty test fixture; no original game data"), 0644); err != nil {
			t.Fatal(err)
		}
	}
	return root
}

func TestStableExistingInstallationPrerequisites(t *testing.T) {
	for _, imageMode := range []bool{false, true} {
		if err := existingInstallation(makeExistingInstallation(t, imageMode)); err != nil {
			t.Fatal(err)
		}
	}
	if err := existingInstallation(""); err == nil {
		t.Fatal("Empty installation path accepted")
	}
	if err := existingInstallation(t.TempDir()); err == nil {
		t.Fatal("Empty directory accepted as existing installation")
	}
	for _, rel := range []string{"StarshipTroopers.exe", "stta-re.dll", "D3D.dll", "D3D_orig.dll", "units/st_db_attr.txt"} {
		for _, kind := range []string{"missing", "empty", "directory"} {
			t.Run(rel+"/"+kind, func(t *testing.T) {
				root := makeExistingInstallation(t, false)
				path := filepath.Join(root, filepath.FromSlash(rel))
				if err := os.Remove(path); err != nil {
					t.Fatal(err)
				}
				if kind == "empty" {
					if err := os.WriteFile(path, nil, 0644); err != nil {
						t.Fatal(err)
					}
				} else if kind == "directory" {
					if err := os.Mkdir(path, 0755); err != nil {
						t.Fatal(err)
					}
				}
				if err := existingInstallation(root); err == nil {
					t.Fatalf("Accepted %s prerequisite %s", kind, rel)
				}
			})
		}
	}
	root := makeExistingInstallation(t, false)
	if err := os.RemoveAll(filepath.Join(root, "missions")); err != nil {
		t.Fatal(err)
	}
	if err := os.Mkdir(filepath.Join(root, "missions"), 0755); err != nil {
		t.Fatal(err)
	}
	if err := existingInstallation(root); err == nil {
		t.Fatal("Empty missions directory accepted")
	}
}

func TestStableExistingInstallationRejectsLinkedRequiredPaths(t *testing.T) {
	root := makeExistingInstallation(t, false)
	original := filepath.Join(root, "units")
	relocated := filepath.Join(t.TempDir(), "units")
	if err := os.Rename(original, relocated); err != nil {
		t.Fatal(err)
	}
	if err := os.Symlink(relocated, original); err != nil {
		t.Skipf("Host cannot create test symlinks: %v", err)
	}
	if err := existingInstallation(root); err == nil {
		t.Fatal("Linked prerequisite directory accepted")
	}
}
