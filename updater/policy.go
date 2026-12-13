package main

import (
	"fmt"
	"io"
	"os"
	"path/filepath"
	"strings"
)

// This is the explicitly reviewed legacy payload surface, not a directory
// wildcard. New content needs a deliberate updater policy change before it
// can become part of the stable channel. Release metadata and source archives
// are separate downloads and never belong in the installed game payload.
var stablePayloadModes = func() map[string]string {
	modes := map[string]string{
		"stta-re.dll":                   "replace",
		"d3d.dll":                       "replace",
		"federationwar/progression.ini": "replace",
		"federationwar/ranks.ini":       "replace",
		"federationwar/medals.ini":      "preserve",
		"federationwar/ui.ini":          "preserve",
		"federationwar/enemies.ini":     "preserve",
		"federationwar/visuals.ini":     "preserve",
		"briefing-layout.md":            "replace",
		"crowd-stability.md":            "replace",
		"equipment-expansion.md":        "replace",
		"hud-detail.md":                 "replace",
		"mission-hive-audit.md":         "replace",
		"platoon-expansion.md":          "replace",
		"re-stta-license.txt":           "replace",
		"re-stta-notice.txt":            "replace",
		"readme-career.md":              "replace",
		"sha256.txt":                    "replace",
		"visual-upgrade.md":             "replace",
	}
	// Arsenal & Doctrine: exact reviewed new paths, never a directory wildcard.
	for _, name := range []string{
		"arsenal-doctrine.md",
		"federationwar/medals/classic-v3/00_sealofreturn_v3_hd.png",
		"federationwar/medals/classic-v3/00_sealofreturn_v3_hd.ppm",
		"federationwar/medals/classic-v3/00_sealofreturn_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/01_flintneedle_v3_hd.png",
		"federationwar/medals/classic-v3/01_flintneedle_v3_hd.ppm",
		"federationwar/medals/classic-v3/01_flintneedle_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/02_watchorbit_v3_hd.png",
		"federationwar/medals/classic-v3/02_watchorbit_v3_hd.ppm",
		"federationwar/medals/classic-v3/02_watchorbit_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/03_copperbreach_v3_hd.png",
		"federationwar/medals/classic-v3/03_copperbreach_v3_hd.ppm",
		"federationwar/medals/classic-v3/03_copperbreach_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/04_blackmeridian_v3_hd.png",
		"federationwar/medals/classic-v3/04_blackmeridian_v3_hd.ppm",
		"federationwar/medals/classic-v3/04_blackmeridian_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/05_bughousei_v3_hd.png",
		"federationwar/medals/classic-v3/05_bughousei_v3_hd.ppm",
		"federationwar/medals/classic-v3/05_bughousei_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/06_klendathuservice_v3_hd.png",
		"federationwar/medals/classic-v3/06_klendathuservice_v3_hd.ppm",
		"federationwar/medals/classic-v3/06_klendathuservice_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/07_assaultqualified_v3_hd.png",
		"federationwar/medals/classic-v3/07_assaultqualified_v3_hd.ppm",
		"federationwar/medals/classic-v3/07_assaultqualified_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/08_fieldendurance_v3_hd.png",
		"federationwar/medals/classic-v3/08_fieldendurance_v3_hd.ppm",
		"federationwar/medals/classic-v3/08_fieldendurance_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/09_sectionleader_v3_hd.png",
		"federationwar/medals/classic-v3/09_sectionleader_v3_hd.ppm",
		"federationwar/medals/classic-v3/09_sectionleader_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/10_arachnidreaper_v3_hd.png",
		"federationwar/medals/classic-v3/10_arachnidreaper_v3_hd.ppm",
		"federationwar/medals/classic-v3/10_arachnidreaper_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/11_exterminationcross_v3_hd.png",
		"federationwar/medals/classic-v3/11_exterminationcross_v3_hd.ppm",
		"federationwar/medals/classic-v3/11_exterminationcross_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/12_veteranstar_v3_hd.png",
		"federationwar/medals/classic-v3/12_veteranstar_v3_hd.ppm",
		"federationwar/medals/classic-v3/12_veteranstar_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/13_masterofarms_v3_hd.png",
		"federationwar/medals/classic-v3/13_masterofarms_v3_hd.ppm",
		"federationwar/medals/classic-v3/13_masterofarms_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/14_livinglegend_v3_hd.png",
		"federationwar/medals/classic-v3/14_livinglegend_v3_hd.ppm",
		"federationwar/medals/classic-v3/14_livinglegend_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/15_ironvanguard_v3_hd.png",
		"federationwar/medals/classic-v3/15_ironvanguard_v3_hd.ppm",
		"federationwar/medals/classic-v3/15_ironvanguard_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/16_campaignlaureate_v3_hd.png",
		"federationwar/medals/classic-v3/16_campaignlaureate_v3_hd.ppm",
		"federationwar/medals/classic-v3/16_campaignlaureate_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/17_stormbreaker_v3_hd.png",
		"federationwar/medals/classic-v3/17_stormbreaker_v3_hd.ppm",
		"federationwar/medals/classic-v3/17_stormbreaker_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/18_steelguardian_v3_hd.png",
		"federationwar/medals/classic-v3/18_steelguardian_v3_hd.ppm",
		"federationwar/medals/classic-v3/18_steelguardian_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/19_federationparagon_v3_hd.png",
		"federationwar/medals/classic-v3/19_federationparagon_v3_hd.ppm",
		"federationwar/medals/classic-v3/19_federationparagon_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/20_scourgeofhive_v3_hd.png",
		"federationwar/medals/classic-v3/20_scourgeofhive_v3_hd.ppm",
		"federationwar/medals/classic-v3/20_scourgeofhive_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/21_eternalwatch_v3_hd.png",
		"federationwar/medals/classic-v3/21_eternalwatch_v3_hd.ppm",
		"federationwar/medals/classic-v3/21_eternalwatch_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/22_bastionterra_v3_hd.png",
		"federationwar/medals/classic-v3/22_bastionterra_v3_hd.ppm",
		"federationwar/medals/classic-v3/22_bastionterra_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/23_spearhead_v3_hd.png",
		"federationwar/medals/classic-v3/23_spearhead_v3_hd.ppm",
		"federationwar/medals/classic-v3/23_spearhead_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/24_klendathucross_v3_hd.png",
		"federationwar/medals/classic-v3/24_klendathucross_v3_hd.ppm",
		"federationwar/medals/classic-v3/24_klendathucross_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/25_fieldengineer_v3_hd.png",
		"federationwar/medals/classic-v3/25_fieldengineer_v3_hd.ppm",
		"federationwar/medals/classic-v3/25_fieldengineer_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/26_combatmedic_v3_hd.png",
		"federationwar/medals/classic-v3/26_combatmedic_v3_hd.ppm",
		"federationwar/medals/classic-v3/26_combatmedic_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/27_fieldengineerii_v3_hd.png",
		"federationwar/medals/classic-v3/27_fieldengineerii_v3_hd.ppm",
		"federationwar/medals/classic-v3/27_fieldengineerii_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/28_combatmedicii_v3_hd.png",
		"federationwar/medals/classic-v3/28_combatmedicii_v3_hd.ppm",
		"federationwar/medals/classic-v3/28_combatmedicii_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/29_fieldengineeriii_v3_hd.png",
		"federationwar/medals/classic-v3/29_fieldengineeriii_v3_hd.ppm",
		"federationwar/medals/classic-v3/29_fieldengineeriii_v3_hd_l.ppm",
		"federationwar/medals/classic-v3/30_combatmediciii_v3_hd.png",
		"federationwar/medals/classic-v3/30_combatmediciii_v3_hd.ppm",
		"federationwar/medals/classic-v3/30_combatmediciii_v3_hd_l.ppm",
		"federationwar/modules/emergency_trauma.png",
		"federationwar/modules/emergency_trauma.ppm",
		"federationwar/modules/emergency_trauma_l.ppm",
		"federationwar/modules/powered_mobility.png",
		"federationwar/modules/powered_mobility.ppm",
		"federationwar/modules/powered_mobility_l.ppm",
		"federationwar/modules/reactive_armor.png",
		"federationwar/modules/reactive_armor.ppm",
		"federationwar/modules/reactive_armor_l.ppm",
		"federationwar/modules/tactical_uplink.png",
		"federationwar/modules/tactical_uplink.ppm",
		"federationwar/modules/tactical_uplink_l.ppm",
	} {
		modes[name] = "replace"
	}
	medals := []string{
		"00_SealOfReturn", "01_FlintNeedle", "02_WatchOrbit", "03_CopperBreach",
		"04_BlackMeridian", "05_BughouseI", "06_KlendathuService",
		"07_AssaultQualified", "08_FieldEndurance", "09_SectionLeader",
		"10_ArachnidReaper", "11_ExterminationCross", "12_VeteranStar",
		"13_MasterOfArms", "14_LivingLegend", "15_IronVanguard",
		"16_CampaignLaureate", "17_Stormbreaker", "18_SteelGuardian",
		"19_FederationParagon",
	}
	for _, medal := range medals {
		for _, suffix := range []string{"_hd.png", "_hd.ppm", "_hd_l.ppm"} {
			modes["federationwar/medals/"+strings.ToLower(medal)+suffix] = "replace"
		}
	}
	// Keep the reviewed legacy v5 paths and admit only the accepted v6 rank set.
	// This is an exact version/grade/suffix list, never a rank-directory wildcard.
	for _, version := range []int{5, 6} {
		for grade := 0; grade < 15; grade++ {
			for _, suffix := range []string{".png", ".ppm", "_hd.png", "_l.ppm"} {
				modes[fmt.Sprintf("federationwar/ranks/grade%02d_v%d%s", grade, version, suffix)] = "replace"
			}
		}
	}
	for path := range rendererPins {
		modes[strings.ToLower(path)] = "replace"
	}
	return modes
}()

func validateStablePayloadPath(path, mode string) error {
	if err := safePath(path); err != nil {
		return err
	}
	expected, ok := stablePayloadModes[strings.ToLower(path)]
	if !ok {
		return fmt.Errorf("File is outside the stable legacy payload: %s", path)
	}
	if mode != expected {
		return fmt.Errorf("Invalid install mode for %s: expected %s", path, expected)
	}
	return nil
}

// Required files are identified by their installed roles. This checks an
// existing legacy installation, not ownership or authenticity of game data.
// The updater never supplies the original EXE, original renderer or missions.
func existingInstallation(root string) error {
	if strings.TrimSpace(root) == "" {
		return fmt.Errorf("Select an existing re-stta 0.3.1 game folder")
	}
	info, err := os.Lstat(root)
	if err != nil || !info.IsDir() {
		return fmt.Errorf("Game folder does not exist or is not a directory: %s", root)
	}
	if err = checkReparse(root); err != nil {
		return err
	}
	for _, rel := range []string{
		"StarshipTroopers.exe", "stta-re.dll", "D3D.dll", "units/st_db_attr.txt",
	} {
		if err = requiredInstalledFile(root, rel); err != nil {
			return err
		}
	}
	// The native renderer supports its generated image and its original DLL
	// forwarding mode. Require usable source data for at least one of them.
	if requiredInstalledFile(root, "D3D_orig.dll") != nil &&
		requiredInstalledFile(root, "stta-d3d-image.bin") != nil {
		return fmt.Errorf("This folder lacks a usable D3D_orig.dll or stta-d3d-image.bin; install re-stta 0.3.1 first")
	}
	missionPath, err := installedPath(root, "missions")
	if err != nil {
		return err
	}
	info, err = os.Lstat(missionPath)
	if err != nil || !info.IsDir() {
		return fmt.Errorf("Existing game missions directory is missing")
	}
	dir, err := os.Open(missionPath)
	if err != nil {
		return fmt.Errorf("Cannot read the existing missions directory: %w", err)
	}
	_, readErr := dir.Readdirnames(1)
	closeErr := dir.Close()
	if readErr == io.EOF {
		return fmt.Errorf("The existing missions directory is empty")
	}
	if readErr != nil {
		return fmt.Errorf("Cannot read the existing missions directory: %w", readErr)
	}
	return closeErr
}

func installedPath(root, rel string) (string, error) {
	p := root
	for _, component := range strings.Split(rel, "/") {
		p = filepath.Join(p, component)
		if err := checkReparse(p); err != nil {
			return "", err
		}
	}
	return p, nil
}

func requiredInstalledFile(root, rel string) error {
	p, err := installedPath(root, rel)
	if err != nil {
		return err
	}
	info, err := os.Lstat(p)
	if err != nil || !info.Mode().IsRegular() || info.Size() == 0 {
		return fmt.Errorf("Required installed game file is missing, empty or not a regular file: %s", rel)
	}
	return nil
}
