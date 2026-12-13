package main

import (
	"encoding/json"
	"errors"
	"io"
	"net/http"
	"net/url"
	"regexp"
	"strings"
	"time"
)

// Set only at build time with -X main.publicRepository=owner/repository.
// The installed client never reads tokens, private Actions runs, or local feeds.
// Explicit local ZIP imports use the same payload policy without a network feed.
var publicRepository = "Dottorpelli/federation-war"

const updaterVersion = "3.4.0"
const stableDescriptorName = "fw-stable.json"

var repositoryPattern = regexp.MustCompile(`^[A-Za-z0-9][A-Za-z0-9_.-]*/[A-Za-z0-9][A-Za-z0-9_.-]*$`)
var versionPattern = regexp.MustCompile(`^v(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$`)
var shaPattern = regexp.MustCompile(`^[0-9a-f]{64}$`)
var commitPattern = regexp.MustCompile(`^[0-9a-f]{40}$`)

// Run and Artifact retain the v2 installation journal's identifiers. Here they
// describe a public Release and its ZIP asset, never a private Actions artifact.
type Run struct {
	ID      int64
	HeadSHA string
	Tag     string
	HTMLURL string
	Name    string
	Summary string
	Source  string
}
type Artifact struct {
	ID          int64
	Name        string
	Digest      string
	Size        int64
	DownloadURL string
	ManifestSHA string
}
type releaseAsset struct {
	ID     int64  `json:"id"`
	Name   string `json:"name"`
	Size   int64  `json:"size"`
	Digest string `json:"digest"`
	URL    string `json:"browser_download_url"`
	State  string `json:"state"`
}
type publicRelease struct {
	ID         int64          `json:"id"`
	Tag        string         `json:"tag_name"`
	Name       string         `json:"name"`
	HTMLURL    string         `json:"html_url"`
	Draft      bool           `json:"draft"`
	Prerelease bool           `json:"prerelease"`
	Published  string         `json:"published_at"`
	Assets     []releaseAsset `json:"assets"`
}
type StableDescriptor struct {
	Schema         int    `json:"schema"`
	Channel        string `json:"channel"`
	RuntimeChannel string `json:"runtime_channel"`
	Version        string `json:"version"`
	Commit         string `json:"commit"`
	Package        struct {
		Name   string `json:"name"`
		SHA256 string `json:"sha256"`
		Size   int64  `json:"size"`
	} `json:"package"`
	ManifestSHA string `json:"manifest_sha256"`
}

func canonicalReleaseURL(tag string) string {
	return "https://github.com/" + publicRepository + "/releases/tag/" + tag
}
func canonicalAssetURL(tag, name string) string {
	return "https://github.com/" + publicRepository + "/releases/download/" + tag + "/" + name
}
func publicURL(raw string) error {
	u, e := url.Parse(raw)
	if e != nil || u.Scheme != "https" || u.User != nil || u.Port() != "" || u.Fragment != "" {
		return errors.New("Only public HTTPS GitHub downloads are allowed")
	}
	switch u.Host {
	case "api.github.com", "github.com", "release-assets.githubusercontent.com", "objects.githubusercontent.com":
		return nil
	default:
		return errors.New("The download redirected outside GitHub's public release hosts")
	}
}
func client() *http.Client {
	return &http.Client{Timeout: 180 * time.Second, CheckRedirect: func(req *http.Request, via []*http.Request) error {
		if len(via) > 8 {
			return errors.New("Too many download redirects")
		}
		// Always anonymous, including when a redirect crosses GitHub hosts.
		req.Header.Del("Authorization")
		req.Header.Del("Cookie")
		return publicURL(req.URL.String())
	}}
}
func get(c *http.Client, address string, limit int64) ([]byte, error) {
	return getProgress(c, address, limit, nil)
}
func getProgress(c *http.Client, address string, limit int64, progress func(int64, int64)) ([]byte, error) {
	if e := publicURL(address); e != nil {
		return nil, e
	}
	req, e := http.NewRequest("GET", address, nil)
	if e != nil {
		return nil, e
	}
	req.Header.Set("Accept", "application/vnd.github+json")
	req.Header.Set("X-GitHub-Api-Version", "2022-11-28")
	req.Header.Set("User-Agent", "Federation-War-Updater/"+updaterVersion)
	res, e := c.Do(req)
	if e != nil {
		return nil, fail("Public GitHub connection: %v", e)
	}
	defer res.Body.Close()
	if res.StatusCode != http.StatusOK {
		if res.StatusCode == http.StatusNotFound {
			return nil, errors.New("No public stable release is available yet. Check the project's Releases page and try again later")
		}
		if res.StatusCode == http.StatusForbidden || res.StatusCode == http.StatusTooManyRequests {
			return nil, errors.New("GitHub has limited anonymous requests. Try again later; no login or token is needed")
		}
		return nil, fail("Public GitHub download returned HTTP %d", res.StatusCode)
	}
	if res.ContentLength > limit {
		return nil, errors.New("The download exceeds the allowed size")
	}
	var reader io.Reader = res.Body
	if progress != nil {
		reader = &progressReader{r: reader, total: res.ContentLength, update: progress}
	}
	b, e := io.ReadAll(io.LimitReader(reader, limit+1))
	if e != nil {
		return nil, e
	}
	if int64(len(b)) > limit {
		return nil, errors.New("The download exceeds the allowed size")
	}
	return b, nil
}

type progressReader struct {
	r           io.Reader
	total, done int64
	update      func(int64, int64)
}

func (p *progressReader) Read(b []byte) (int, error) {
	n, e := p.r.Read(b)
	p.done += int64(n)
	if n > 0 {
		p.update(p.done, p.total)
	}
	return n, e
}
func digestSHA(digest string) (string, error) {
	if !strings.HasPrefix(digest, "sha256:") || !shaPattern.MatchString(strings.TrimPrefix(digest, "sha256:")) {
		return "", errors.New("The release asset has no valid GitHub SHA-256 digest")
	}
	return strings.TrimPrefix(digest, "sha256:"), nil
}
func findReleaseAsset(r publicRelease, name string, maxSize int64) (releaseAsset, error) {
	var found releaseAsset
	for _, a := range r.Assets {
		if a.Name == name {
			if found.ID != 0 {
				return found, fail("Duplicate release asset: %s", name)
			}
			found = a
		}
	}
	if found.ID <= 0 || found.Size <= 0 || found.Size > maxSize || found.State != "uploaded" {
		return found, fail("The stable release is missing a complete %s asset", name)
	}
	if found.URL != canonicalAssetURL(r.Tag, name) {
		return found, fail("Unexpected public release download address for %s", name)
	}
	if _, e := digestSHA(found.Digest); e != nil {
		return found, e
	}
	return found, nil
}
func latest(c *http.Client) (Run, Artifact, error) {
	var run Run
	var art Artifact
	if !repositoryPattern.MatchString(publicRepository) {
		return run, art, errors.New("Invalid public repository configured in this updater")
	}
	b, e := get(c, "https://api.github.com/repos/"+publicRepository+"/releases/latest", 4<<20)
	if e != nil {
		return run, art, e
	}
	var release publicRelease
	if e = json.Unmarshal(b, &release); e != nil {
		return run, art, fail("Invalid public release metadata: %v", e)
	}
	return resolveRelease(c, release)
}

func validateRelease(release publicRelease) error {
	if release.ID <= 0 || release.Draft || release.Prerelease || !versionPattern.MatchString(release.Tag) || release.Published == "" || release.HTMLURL != canonicalReleaseURL(release.Tag) {
		return errors.New("Only published stable vX.Y.Z releases from this project can be installed")
	}
	if _, e := time.Parse(time.RFC3339, release.Published); e != nil {
		return errors.New("The stable release has an invalid publication date")
	}
	return nil
}

func resolveRelease(c *http.Client, release publicRelease) (Run, Artifact, error) {
	var run Run
	var art Artifact
	if e := validateRelease(release); e != nil {
		return run, art, e
	}
	descriptorAsset, e := findReleaseAsset(release, stableDescriptorName, 64<<10)
	if e != nil {
		return run, art, e
	}
	b, e := get(c, descriptorAsset.URL, 64<<10)
	if e != nil {
		return run, art, e
	}
	descriptorSHA, _ := digestSHA(descriptorAsset.Digest)
	if int64(len(b)) != descriptorAsset.Size || hash(b) != descriptorSHA {
		return run, art, errors.New("The stable descriptor does not match GitHub's SHA-256 and size")
	}
	var descriptor StableDescriptor
	if e = decodeJSON(b, &descriptor); e != nil {
		return run, art, fail("Invalid stable descriptor: %v", e)
	}
	packageName := "Federation-War-" + release.Tag + ".zip"
	if descriptor.Schema != 1 || descriptor.Channel != "stable" || descriptor.RuntimeChannel != channel || descriptor.Version != release.Tag || !commitPattern.MatchString(descriptor.Commit) || descriptor.Package.Name != packageName || descriptor.Package.Size <= 0 || descriptor.Package.Size > maxDownload || !shaPattern.MatchString(descriptor.Package.SHA256) || !shaPattern.MatchString(descriptor.ManifestSHA) {
		return run, art, errors.New("The stable descriptor does not match this release or the Federation War channel")
	}
	packageAsset, e := findReleaseAsset(release, packageName, maxDownload)
	if e != nil {
		return run, art, e
	}
	packageSHA, _ := digestSHA(packageAsset.Digest)
	if packageAsset.Size != descriptor.Package.Size || packageSHA != descriptor.Package.SHA256 {
		return run, art, errors.New("The package metadata does not match the stable descriptor")
	}
	if usesCatalog(release.Tag) {
		if e := loadTaggedBuild(c, descriptor); e != nil {
			return run, art, e
		}
	}
	name, summary := versionIdentity(release.Tag, descriptor.Commit, release.Name)
	run = Run{ID: release.ID, HeadSHA: descriptor.Commit, Tag: release.Tag, HTMLURL: release.HTMLURL, Name: name, Summary: summary, Source: "public-stable"}
	art = Artifact{ID: packageAsset.ID, Name: packageAsset.Name, Digest: packageAsset.Digest, Size: packageAsset.Size, DownloadURL: packageAsset.URL, ManifestSHA: descriptor.ManifestSHA}
	return run, art, nil
}

func installedCandidate(st State, r Run, a Artifact) bool {
	return st.Source == runSource(r) && st.Release == r.Tag && st.Commit == r.HeadSHA && st.PackageSHA == strings.TrimPrefix(a.Digest, "sha256:")
}
func candidateState(r Run, a Artifact, last string) State {
	return State{Artifact: a.ID, Commit: r.HeadSHA, Last: last, Source: runSource(r), Release: r.Tag, PackageSHA: strings.TrimPrefix(a.Digest, "sha256:")}
}

func runSource(r Run) string {
	if r.Source == "" {
		return "public-stable"
	} // Existing v3 callers and journals.
	return r.Source
}

// A public stable package is not authenticated by a detached signature. Trust
// comes from the configured GitHub project over HTTPS; the independent digests
// detect corruption and mismatched release metadata before any game write.
