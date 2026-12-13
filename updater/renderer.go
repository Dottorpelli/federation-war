package main

import (
	"fmt"
	"strings"
)

// Each approved release has a distinct runtime and package digest. Pin the four
// renderer files and the two corresponding game DLLs at both boundaries.
const rendererCommit = "d77eefcbd8abf35d0299f5dbc9b9ea762dcef2c5"

var rendererPins = map[string]string{
	"D3D.dll":                                       "4f4a648b4d66916f590a5ac37dfc0db15adfeec6d3fc6a0cc33dfda368ca8adc",
	"FederationWar/Renderer/FW-Renderer.exe":        "a20305599d3d3b5e6c833ec93b5b7fb4d21fde73f33e51962ce6862b202200f2",
	"FederationWar/Renderer/NOTICE.txt":             "cb6c752786796dd519c2a98c6d797eefe7cd1fd910d6a1b15acce594133b85e9",
	"FederationWar/Renderer/NVIDIA-DLSS-LICENSE.txt":"d4216e39ebef5f9b50a6712ebb37beeb5379862a67733a9999c651f21592aaf0",
	"FederationWar/Renderer/nvngx_dlss.dll":         "d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e",
	"stta-re.dll":                                   "6467a69967b71d3f8fa97cb0635967b3cb8b00c138b77cf4e43f55a59b84c489",
}

const serviceCommit = "5bdf09fef0fd12d75a53331079487fc848835a06"

var servicePins = map[string]string{
	"D3D.dll": "eb3c2256a9b417cc986ea6cf7ab3c66086a0c01b14a75fdef27cddf74dbe0747",
	"FederationWar/Renderer/FW-Renderer.exe": "f28b2737b34865dcd38b74059da1c1a85ff84b44511ff17f4e74ac2dc98e15eb",
	"FederationWar/Renderer/NOTICE.txt": "6d1bf817dbf31280abe9e3f4e647d4ac9b063ccdbc5352a74965abc144df1050",
	"FederationWar/Renderer/NVIDIA-DLSS-LICENSE.txt": "d4216e39ebef5f9b50a6712ebb37beeb5379862a67733a9999c651f21592aaf0",
	"FederationWar/Renderer/nvngx_dlss.dll": "d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e",
	"FederationWar/medals/classic-v3/31_SkyMarshalCommendation_v3_hd.png": "ad3093c16ab296c139c847b004d0bbb6dc5221bea475d2501d8a34367616f759",
	"FederationWar/medals/classic-v3/31_SkyMarshalCommendation_v3_hd.ppm": "191d77583309dfc217e81435d9e398b307e706ce5c03bab013301622ce7f57b9",
	"FederationWar/medals/classic-v3/31_SkyMarshalCommendation_v3_hd_l.ppm": "191d77583309dfc217e81435d9e398b307e706ce5c03bab013301622ce7f57b9",
	"stta-re.dll": "6dd5abd4b242289a1b2700a404c719d9f6edc63a9c023e9b130edbc95423edc1",
}

const hiveCommit = "121cc639c6e86b8dd4872db5b13e7fc5198d8333"

var hivePins = map[string]string{
	"D3D.dll": "ed7b1a82f71cc505222582832f2001e3f6fdc27e45bacefb7b3a370e6d58d891",
	"FederationWar/Renderer/FW-Renderer.exe": "474b42feff36348a4a467bbd76e8e72c058dcc7922e93efed606eb5341736254",
	"FederationWar/Renderer/NOTICE.txt": "38534ee95076777ad1db8b211caed3a8cd6c95db6b8c4661e3ed11e289af3960",
	"FederationWar/Renderer/NVIDIA-DLSS-LICENSE.txt": "d4216e39ebef5f9b50a6712ebb37beeb5379862a67733a9999c651f21592aaf0",
	"FederationWar/Renderer/nvngx_dlss.dll": "d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e",
	"FederationWar/medals/classic-v3/31_SkyMarshalCommendation_v3_hd.png": "ad3093c16ab296c139c847b004d0bbb6dc5221bea475d2501d8a34367616f759",
	"FederationWar/medals/classic-v3/31_SkyMarshalCommendation_v3_hd.ppm": "191d77583309dfc217e81435d9e398b307e706ce5c03bab013301622ce7f57b9",
	"FederationWar/medals/classic-v3/31_SkyMarshalCommendation_v3_hd_l.ppm": "191d77583309dfc217e81435d9e398b307e706ce5c03bab013301622ce7f57b9",
	"stta-re.dll": "cc7e00e09886b44d4854514c0f462e0dfded75c6658869fcb07d266c276a189b",
}

func reviewedPins(commit string) map[string]string {
	switch commit {
	case hiveCommit:
		return hivePins
	case serviceCommit:
		return servicePins
	case rendererCommit:
		return rendererPins
	}
	entry, _ := onlineBuild(commit)
	return entry.pins
}

func validateRenderer(files []Payload, commit string, a Artifact) error {
	pins := reviewedPins(commit)
	required := pins != nil
	count := 0
	seen := map[string]bool{}
	for _, p := range files {
		inDir := strings.HasPrefix(strings.ToLower(p.Path), "federationwar/renderer/")
		if strings.HasPrefix(strings.ToLower(p.Path), "federationwar/medals/classic-v3/31_") && pins[p.Path] == "" {
			return fmt.Errorf("Sky Marshal artwork requires the matching release")
		}
		if !required && !inDir {
			continue
		}
		pin, ok := pins[p.Path]
		if !ok && !inDir {
			continue
		}
		if !required || !ok || seen[p.Path] || p.Mode != "replace" || p.SHA != pin || hash(p.Data) != pin {
			return fmt.Errorf("Unexpected renderer or runtime file: %s", p.Path)
		}
		seen[p.Path] = true
		count++
	}
	if required {
		v, ok := knownBuild(commit)
		if !ok || count != len(pins) || len(files) != v.PayloadFiles ||
			a.Digest != "sha256:"+v.PackageSHA || a.ManifestSHA != v.ManifestSHA || a.Size != v.Size {
			return fmt.Errorf("Select the complete reviewed release with its matching renderer")
		}
	}
	return nil
}
