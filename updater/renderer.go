package main

import (
	"fmt"
	"strings"
)

// Only the reviewed G8.2 archive may install the host. Pin the four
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

func validateRenderer(files []Payload, commit string, a Artifact) error {
	required := commit == rendererCommit
	count := 0
	seen := map[string]bool{}
	for _, p := range files {
		inDir := strings.HasPrefix(strings.ToLower(p.Path), "federationwar/renderer/")
		if !required && !inDir {
			continue
		}
		pin, ok := rendererPins[p.Path]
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
		if !ok || count != len(rendererPins) || len(files) != v.PayloadFiles ||
			a.Digest != "sha256:"+v.PackageSHA || a.ManifestSHA != v.ManifestSHA || a.Size != v.Size {
			return fmt.Errorf("Select the complete reviewed release with its matching renderer")
		}
	}
	return nil
}
