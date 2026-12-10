package main

import (
	"encoding/binary"
	"errors"
	"io"
	"os"
	"path/filepath"
)

// Reject an accidentally selected non-game binary before offering a local
// installation. Integrity and allowed paths are checked separately by payload.
func nativeDLL(data []byte) bool {
	if len(data) < 64 || string(data[:2]) != "MZ" {
		return false
	}
	offset := uint64(binary.LittleEndian.Uint32(data[0x3c:0x40]))
	if offset < 64 || offset+24 > uint64(len(data)) {
		return false
	}
	pe := data[offset:]
	if string(pe[:4]) != "PE\x00\x00" || binary.LittleEndian.Uint16(pe[4:6]) != 0x14c {
		return false
	}
	sections := uint64(binary.LittleEndian.Uint16(pe[6:8]))
	optional := uint64(binary.LittleEndian.Uint16(pe[20:22]))
	if sections < 1 || sections > 96 || optional < 96 ||
		offset+24+optional+sections*40 > uint64(len(data)) {
		return false
	}
	return binary.LittleEndian.Uint16(pe[22:24])&0x2000 != 0 && binary.LittleEndian.Uint16(pe[24:26]) == 0x10b
}

func readLocalPackage(path string) (Run, Artifact, []Payload, error) {
	file, e := os.Open(path)
	if e != nil {
		return Run{}, Artifact{}, nil, e
	}
	defer file.Close()
	info, e := file.Stat()
	if e != nil {
		return Run{}, Artifact{}, nil, e
	}
	if !info.Mode().IsRegular() || info.Size() <= 0 || info.Size() > maxDownload {
		return Run{}, Artifact{}, nil, errors.New("Select a regular cumulative update ZIP within the supported size limit")
	}
	data, e := io.ReadAll(io.LimitReader(file, maxDownload+1))
	if e != nil {
		return Run{}, Artifact{}, nil, e
	}
	if int64(len(data)) != info.Size() {
		return Run{}, Artifact{}, nil, errors.New("The selected ZIP changed while it was read")
	}
	return localPackageBytes(data, filepath.Base(path))
}

func localPackageBytes(data []byte, name string) (Run, Artifact, []Payload, error) {
	if len(data) == 0 || int64(len(data)) > maxDownload {
		return Run{}, Artifact{}, nil, errors.New("Invalid local ZIP size")
	}
	files, e := zipFiles(data)
	if e != nil {
		return Run{}, Artifact{}, nil, e
	}
	manifestBytes, ok := files["fw-update.json"]
	if !ok {
		return Run{}, Artifact{}, nil, errors.New("Select the cumulative game update ZIP containing fw-update.json, not a source or symbols archive")
	}
	var manifest Manifest
	if e = decodeJSON(manifestBytes, &manifest); e != nil {
		return Run{}, Artifact{}, nil, e
	}
	if manifest.Schema != 1 || manifest.Channel != channel || !commitPattern.MatchString(manifest.Commit) {
		return Run{}, Artifact{}, nil, errors.New("The local ZIP is not a compatible legacy re-stta 0.3.1 update")
	}
	digest, manifestDigest := hash(data), hash(manifestBytes)
	displayName, summary := versionIdentity("", manifest.Commit, "")
	run := Run{HeadSHA: manifest.Commit, Name: displayName, Summary: summary, Source: "local-package"}
	if known, found := knownBuild(manifest.Commit); found {
		if known.Size != int64(len(data)) || known.PackageSHA != digest || known.ManifestSHA != manifestDigest {
			return Run{}, Artifact{}, nil, errors.New("The ZIP claims a known build but differs from that build's reviewed size or SHA-256 hashes")
		}
		run.Source, run.Tag = "local-verified", known.Tag
	}
	art := Artifact{Name: name, Digest: "sha256:" + digest, Size: int64(len(data)), ManifestSHA: manifestDigest}
	ps, e := payload(data, run, art)
	if e != nil {
		return Run{}, Artifact{}, nil, e
	}
	for _, dll := range []string{"stta-re.dll", "D3D.dll"} {
		if !nativeDLL(files[dll]) {
			return Run{}, Artifact{}, nil, fail("The local package does not contain a valid Win32 x86 DLL: %s", dll)
		}
	}
	return run, art, ps, nil
}
