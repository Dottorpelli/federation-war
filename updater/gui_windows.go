//go:build windows

package main

import (
	"fmt"
	"math"
	"os"
	"path/filepath"
	"runtime"
	"strings"
	"syscall"
	"time"
	"unicode/utf16"
	"unsafe"
)

// Native Win32 UI; no WebView, external runtime or network UI assets.
var (
	user32           = syscall.NewLazyDLL("user32.dll")
	gdi              = syscall.NewLazyDLL("gdi32.dll")
	shell            = syscall.NewLazyDLL("shell32.dll")
	ole              = syscall.NewLazyDLL("ole32.dll")
	comdlg           = syscall.NewLazyDLL("comdlg32.dll")
	openFileDialog   = comdlg.NewProc("GetOpenFileNameW")
	commonDialogErr  = comdlg.NewProc("CommDlgExtendedError")
	systemParameters = user32.NewProc("SystemParametersInfoW")
	unregisterClass  = user32.NewProc("UnregisterClassW")
	copyNativeMemory = syscall.NewLazyDLL("ntdll.dll").NewProc("RtlMoveMemory")
	registerClass    = user32.NewProc("RegisterClassExW")
	createWindow     = user32.NewProc("CreateWindowExW")
	defWindow        = user32.NewProc("DefWindowProcW")
	showWindow       = user32.NewProc("ShowWindow")
	updateWindow     = user32.NewProc("UpdateWindow")
	getMessage       = user32.NewProc("GetMessageW")
	translateMessage = user32.NewProc("TranslateMessage")
	dispatchMessage  = user32.NewProc("DispatchMessageW")
	isDialogMessage  = user32.NewProc("IsDialogMessageW")
	sendMessage      = user32.NewProc("SendMessageW")
	postMessage      = user32.NewProc("PostMessageW")
	setText          = user32.NewProc("SetWindowTextW")
	getText          = user32.NewProc("GetWindowTextW")
	getTextLen       = user32.NewProc("GetWindowTextLengthW")
	enableWindow     = user32.NewProc("EnableWindow")
	destroyWindow    = user32.NewProc("DestroyWindow")
	postQuit         = user32.NewProc("PostQuitMessage")
	messageBox       = user32.NewProc("MessageBoxW")
	loadCursor       = user32.NewProc("LoadCursorW")
	loadIcon         = user32.NewProc("LoadIconW")
	adjustRect       = user32.NewProc("AdjustWindowRectEx")
	getMetrics       = user32.NewProc("GetSystemMetrics")
	getModule        = kernel.NewProc("GetModuleHandleW")
	invalidate       = user32.NewProc("InvalidateRect")
	getClientRect    = user32.NewProc("GetClientRect")
	getFocus         = user32.NewProc("GetFocus")
	setFocus         = user32.NewProc("SetFocus")
	beginPaint       = user32.NewProc("BeginPaint")
	endPaint         = user32.NewProc("EndPaint")
	fillRect         = user32.NewProc("FillRect")
	frameRect        = user32.NewProc("FrameRect")
	drawText         = user32.NewProc("DrawTextW")
	focusRect        = user32.NewProc("DrawFocusRect")
	createBrush      = gdi.NewProc("CreateSolidBrush")
	deleteObject     = gdi.NewProc("DeleteObject")
	setTextColor     = gdi.NewProc("SetTextColor")
	setBkColor       = gdi.NewProc("SetBkColor")
	setBkMode        = gdi.NewProc("SetBkMode")
	selectObject     = gdi.NewProc("SelectObject")
	createFont       = gdi.NewProc("CreateFontW")
	shellExecute     = shell.NewProc("ShellExecuteW")
	browseFolder     = shell.NewProc("SHBrowseForFolderW")
	pathFromID       = shell.NewProc("SHGetPathFromIDListW")
	oleInitialize    = ole.NewProc("OleInitialize")
	oleUninitialize  = ole.NewProc("OleUninitialize")
	freeMem          = ole.NewProc("CoTaskMemFree")
)

const (
	wmCreate      = 1
	wmDestroy     = 2
	wmPaint       = 0xF
	wmPrintClient = 0x318
	wmClose       = 0x10
	wmCommand     = 0x111
	wmDrawItem    = 0x2B
	wmColorEdit   = 0x133
	wmColorStatic = 0x138
	wmApp         = 0x8001
	wmSetFont     = 0x30
	idBrowse      = 101
	idCheck       = 102
	idInstall     = 103
	idRollback    = 104
	idLaunch      = 105
	idOpenRun     = 108
	idOpenBackup  = 109
	idRecover     = 111
	idRoot        = 112
	idRefresh     = 113
	idVersion     = 114
	idLocalZIP    = 115
	wsChild       = 0x40000000
	wsVisible     = 0x10000000
	wsTabstop     = 0x10000
	wsBorder      = 0x800000
	wsVScroll     = 0x200000
)

type rect struct{ L, T, R, B int32 }
type point struct{ X, Y int32 }
type msg struct {
	H       uintptr
	Message uint32
	W, L    uintptr
	Time    uint32
	Pt      point
	Private uint32
}
type wndClass struct {
	Size, Style               uint32
	Proc                      uintptr
	ClsExtra, WndExtra        int32
	Inst, Icon, Cursor, Brush uintptr
	Menu, Name                *uint16
	SmallIcon                 uintptr
}
type paintStruct struct {
	DC                 uintptr
	Erase              int32
	Rc                 rect
	Restore, IncUpdate int32
	Reserved           [32]byte
}
type drawItem struct {
	CtlType, CtlID, ItemID, ItemAction, ItemState uint32
	Hwnd, DC                                      uintptr
	Rc                                            rect
	Data                                          uintptr
}

// WM_DRAWITEM supplies a native DRAWITEMSTRUCT valid for this callback. Copy
// its pointer-free fields through the Windows memory API instead of converting
// an arbitrary LPARAM integer into a Go pointer retained by the GC.
func nativeDrawItem(address uintptr) drawItem {
	var item drawItem
	copyNativeMemory.Call(uintptr(unsafe.Pointer(&item)), address, unsafe.Sizeof(item))
	return item
}

type openFileName struct {
	Size                         uint32
	Owner, Instance              uintptr
	Filter, CustomFilter         *uint16
	MaxCustomFilter, FilterIndex uint32
	File                         *uint16
	MaxFile                      uint32
	FileTitle                    *uint16
	MaxFileTitle                 uint32
	InitialDir, Title            *uint16
	Flags                        uint32
	FileOffset, FileExtension    uint16
	DefaultExt                   *uint16
	CustData, Hook               uintptr
	TemplateName                 *uint16
	Reserved                     uintptr
	ReservedWord, FlagsEx        uint32
}

type browseInfo struct {
	Owner, Root        uintptr
	DisplayName, Title *uint16
	Flags              uint32
	Callback, Param    uintptr
	Image              int32
}

func u16(s string) *uint16 {
	p, _ := syscall.UTF16PtrFromString(strings.ReplaceAll(s, "\x00", ""))
	return p
}
func ptr(p *uint16) uintptr      { return uintptr(unsafe.Pointer(p)) }
func rgb(r, g, b uint32) uintptr { return uintptr(r | g<<8 | b<<16) }

var colBG = rgb(19, 24, 34)
var colPanel = rgb(24, 35, 51)
var colEdit = rgb(10, 17, 29)
var colLine = rgb(79, 104, 132)
var colGold = rgb(219, 180, 99)
var colText = rgb(226, 234, 246)
var colMuted = rgb(157, 181, 208)
var colGreen = rgb(127, 196, 154)
var colRed = rgb(239, 136, 112)
var window uintptr
var brushBG, brushPanel, brushEdit, brushLine uintptr
var fontBody, fontSmall, fontTitle, fontButton, fontMono uintptr
var controls = map[int]uintptr{}
var rootEdit, logEdit, statusLabel, installedLabel, remoteLabel, progressLabel uintptr
var installedHeader, remoteHeader uintptr
var versionCombo, versionSummaryLabel uintptr
var publicVersions, versionChoices, importedVersions []VersionChoice
var localPaths = map[string]string{}
var localIdentities = map[string]string{}
var lastLocalDirectory string
var transactionReady bool
var uiScale = 1.0
var largeFederationIcon, smallFederationIcon uintptr
var mainInstance uintptr

const mainWindowClass = "FWUpdaterVersionBrowserV31"

var uiReady bool
var primaryID = idInstall
var currentRoot string
var candidate *prepared
var busy bool
var progress int
var logText string
var events = make(chan event, 256)
var wndProcPtr = syscall.NewCallback(wndProc)

type prepared struct {
	Root          string
	Run           Run
	Artifact      Artifact
	Payload       []Payload
	ChoiceID      string
	State         State
	Compatibility string
}
type result struct {
	root           string
	state          State
	candidate      *prepared
	status         string
	pending        bool
	versions       []VersionChoice
	loadedVersions bool
	selectedID     string
	localPath      string
	err            error
}
type event struct {
	log      string
	phase    string
	progress int
	done     *result
}

func post(e event)          { events <- e; postMessage.Call(window, wmApp, 0, 0) }
func phase(s string, p int) { post(event{phase: s, progress: p}) }
func appendLog(s string) {
	if s == "" {
		return
	}
	logText += time.Now().Format("15:04:05") + "  " + strings.ReplaceAll(s, "\n", "\r\n") + "\r\n"
	if len(logText) > 60000 {
		logText = logText[len(logText)-50000:]
		if i := strings.Index(logText, "\n"); i >= 0 {
			logText = logText[i+1:]
		}
	}
	label(logEdit, logText)
	sendMessage.Call(logEdit, 0xB1, 0x7fffffff, 0x7fffffff)
	sendMessage.Call(logEdit, 0xB7, 0, 0)
}
func label(h uintptr, s string) {
	if h != 0 {
		setText.Call(h, ptr(u16(s)))
	}
}
func value(h uintptr) string {
	n, _, _ := getTextLen.Call(h)
	if n > 32767 {
		return ""
	}
	b := make([]uint16, n+1)
	getText.Call(h, uintptr(unsafe.Pointer(&b[0])), n+1)
	return syscall.UTF16ToString(b)
}
func enabled(h uintptr, v bool) {
	if h == 0 {
		return
	}
	n := uintptr(0)
	if v {
		n = 1
	}
	enableWindow.Call(h, n)
	invalidate.Call(h, 0, 1)
}
func scaleCoord(n int) int { return int(math.Round(float64(n) * uiScale)) }
func scaleRect(r rect) rect {
	return rect{int32(scaleCoord(int(r.L))), int32(scaleCoord(int(r.T))), int32(scaleCoord(int(r.R))), int32(scaleCoord(int(r.B)))}
}

func font(height, weight int, face string) uintptr {
	height = scaleCoord(height)
	h, _, _ := createFont.Call(uintptr(height), 0, 0, 0, uintptr(weight), 0, 0, 0, 1, 0, 0, 5, 0, ptr(u16(face)))
	return h
}
func brush(c uintptr) uintptr { h, _, _ := createBrush.Call(c); return h }
func mk(class, s string, id, x, y, w, h int, style, ex, fo uintptr) uintptr {
	a, _, _ := createWindow.Call(ex, ptr(u16(class)), ptr(u16(s)), wsChild|wsVisible|style, uintptr(scaleCoord(x)), uintptr(scaleCoord(y)), uintptr(scaleCoord(w)), uintptr(scaleCoord(h)), window, uintptr(id), 0, 0)
	if a == 0 {
		panic("CreateWindow " + class)
	}
	if fo != 0 {
		sendMessage.Call(a, wmSetFont, fo, 1)
	}
	if id != 0 {
		controls[id] = a
	}
	return a
}
func txt(s string, x, y, w, h int, f uintptr) uintptr { return mk("STATIC", s, 0, x, y, w, h, 0, 0, f) }
func button(id int, s string, x, y, w, h int) uintptr {
	return mk("BUTTON", s, id, x, y, w, h, wsTabstop|0xB, 0, fontButton)
}
func edit(s string, id, x, y, w, h int, style uintptr, fo uintptr) uintptr {
	return mk("EDIT", s, id, x, y, w, h, wsTabstop|wsBorder|style, 0, fo)
}
func rectFill(dc uintptr, r rect, b uintptr) { fillRect.Call(dc, uintptr(unsafe.Pointer(&r)), b) }
func outline(dc uintptr, r rect, b uintptr)  { frameRect.Call(dc, uintptr(unsafe.Pointer(&r)), b) }
func colorRect(dc uintptr, r rect, c uintptr) {
	b := brush(c)
	rectFill(dc, r, b)
	deleteObject.Call(b)
}
func drawString(dc uintptr, s string, r rect, f, c uintptr, flags uintptr) {
	old, _, _ := selectObject.Call(dc, f)
	setBkMode.Call(dc, 1)
	setTextColor.Call(dc, c)
	drawText.Call(dc, ptr(u16(s)), ^uintptr(0), uintptr(unsafe.Pointer(&r)), flags)
	selectObject.Call(dc, old)
}
func confirm(s string) bool {
	v, _, _ := messageBox.Call(window, ptr(u16(s)), ptr(u16("FEDERATION WAR // Confirm")), 0x4|0x20|0x100)
	return v == 6
}
func alert(s string) {
	messageBox.Call(window, ptr(u16(s)), ptr(u16("FEDERATION WAR // Notice")), 0x30)
}
func shellOpen(s string) {
	h, _, _ := shellExecute.Call(window, ptr(u16("open")), ptr(u16(s)), 0, 0, 1)
	if h <= 32 {
		alert("Unable to open: " + s)
	}
}
func initialRoot() string {
	exe, _ := os.Executable()
	cwd, _ := os.Getwd()
	home, _ := os.UserHomeDir()
	for _, r := range []string{filepath.Dir(exe), cwd, filepath.Join(home, "Desktop", "stta")} {
		if gitroot(r) {
			return r
		}
	}
	return filepath.Join(home, "Desktop", "stta")
}
func validateRoot(s string) (string, error) {
	s = strings.Trim(strings.TrimSpace(s), "\"")
	if s == "" {
		return "", fail("Choose your existing STTA game folder.")
	}
	r, e := filepath.Abs(s)
	if e != nil {
		return "", e
	}
	if e = existingInstallation(r); e != nil {
		return "", e
	}
	if e = checkReparse(r); e != nil {
		return "", e
	}
	return r, nil
}
func openRoot(s string) (string, func(), error) {
	r, e := validateRoot(s)
	if e != nil {
		return "", nil, e
	}
	for _, p := range []string{app, filepath.Join(app, "backups"), filepath.Join(app, "lock"), filepath.Join(app, "state.json"), filepath.Join(app, "pending")} {
		if e = checkReparse(filepath.Join(r, p)); e != nil {
			return "", nil, e
		}
	}
	if e = os.MkdirAll(filepath.Join(r, app, "backups"), 0755); e != nil {
		return "", nil, e
	}
	unlock, e := lockUpdater(filepath.Join(r, app, "lock"))
	return r, unlock, e
}
func short(s string) string {
	if len(s) > 7 {
		return s[:7]
	}
	if s == "" {
		return "not recorded"
	}
	return s
}
func stateLabels() {
	r, e := validateRoot(value(rootEdit))
	currentRoot = ""
	transactionReady = false
	for _, id := range []int{idRecover, idRollback, idLaunch, idOpenBackup} {
		enabled(controls[id], false)
	}
	if e != nil {
		label(installedLabel, "Choose an existing game folder")
		return
	}
	currentRoot = r
	st, e := readState(r)
	if e != nil {
		label(installedLabel, "Update state could not be read")
		return
	}
	observed, observeError := observedInstalledState(r, st)
	if observeError != nil {
		label(installedLabel, "Installed version could not be identified")
	} else {
		label(installedLabel, versionDisplay(observed.Release, observed.Commit))
	}
	id, pe := pending(r)
	transactionReady = pe == nil && id == ""
	if !transactionReady {
		label(statusLabel, "RECOVERY REQUIRED")
		enabled(controls[idRecover], !busy && pe == nil)
	}
	enabled(controls[idRollback], !busy && transactionReady && st.Last != "")
	enabled(controls[idLaunch], !busy && transactionReady)
	enabled(controls[idOpenBackup], !busy && exists(filepath.Join(r, app, "backups")))
}

func setBusy(v bool) {
	busy = v
	for _, id := range []int{idBrowse, idCheck, idInstall, idRollback, idLaunch, idOpenRun, idOpenBackup, idRecover, idRoot, idRefresh, idVersion, idLocalZIP} {
		enabled(controls[id], !v)
	}
	stateLabels()
	_, selected := selectedVersion()
	enabled(controls[idCheck], !busy && selected && currentRoot != "" && transactionReady)
	enabled(controls[idLocalZIP], !busy && currentRoot != "" && transactionReady)
	ready := preparedForSelection()
	enabled(controls[idInstall], !busy && transactionReady && ready != nil)
	enabled(controls[idOpenRun], !busy && ready != nil && ready.Run.HTMLURL != "")
	invalidate.Call(window, 0, 0)
}

func refresh() {
	candidate = nil
	label(remoteLabel, "Not verified")
	label(statusLabel, "READY")
	label(progressLabel, "Choose a version, then verify its package")
	progress = 0
	updateChoiceSummary()
	setBusy(false)
}

func start(task func() result) {
	if busy {
		return
	}
	setBusy(true)
	go func() { r := task(); post(event{done: &r}) }()
}
func selectedVersion() (VersionChoice, bool) {
	if versionCombo == 0 {
		return VersionChoice{}, false
	}
	index, _, _ := sendMessage.Call(versionCombo, 0x147, 0, 0) // CB_GETCURSEL
	if index >= uintptr(len(versionChoices)) {
		return VersionChoice{}, false
	}
	return versionChoices[int(index)], true
}
func preparedForSelection() *prepared {
	choice, ok := selectedVersion()
	if !ok || candidate == nil || candidate.ChoiceID != choice.ID || candidate.Root != currentRoot {
		return nil
	}
	textRoot := strings.Trim(strings.TrimSpace(value(rootEdit)), "\"")
	actual, e := filepath.Abs(textRoot)
	if e != nil || textRoot == "" || !strings.EqualFold(filepath.Clean(actual), filepath.Clean(candidate.Root)) {
		return nil
	}
	return candidate
}
func choiceLabel(choice VersionChoice) string {
	identity := choice.Tag
	if identity == "" {
		identity = short(choice.Commit)
	}
	kind := "Public"
	if choice.Local {
		kind = "Local ZIP"
	} else if localPaths[choice.ID] != "" {
		kind = "Public + local ZIP"
	}
	return choice.Name + "  /  " + identity + "  [" + kind + "]"
}
func compatibilityNote(root string, st State, run Run) string {
	note, e := installationCompatibility(root, st, run)
	if e != nil {
		return "Save compatibility could not be verified: " + e.Error() + "\nKeep a compatible campaign backup before changing versions."
	}
	return note
}
func sourceDisplay(run Run) string {
	switch run.Source {
	case "local-verified":
		return "Local ZIP — matches a known Federation War build"
	case "local-package":
		return "Local ZIP — package integrity checked; publisher not verified"
	default:
		return "Public release — verified against the project's GitHub metadata"
	}
}
func updateChoiceSummary() {
	choice, ok := selectedVersion()
	if !ok {
		label(versionSummaryLabel, "Refresh the public version list, or open a local update ZIP.")
		return
	}
	summary := choice.Summary
	if choice.Local || localPaths[choice.ID] != "" {
		if localPaths[choice.ID] == "" {
			summary = "Local ZIP required. " + summary
		} else {
			summary = "Local ZIP selected. " + summary
		}
	}
	label(versionSummaryLabel, summary)
}
func versionSelectionChanged() {
	candidate = nil
	label(remoteLabel, "Not verified")
	label(statusLabel, "READY")
	label(progressLabel, "Choose a version, then verify its package")
	progress = 0
	updateChoiceSummary()
	setBusy(busy)
}
func rebuildVersionChoices(desiredID string, chooseFirst bool) {
	versionChoices = nil
	seen := map[string]bool{}
	for _, group := range [][]VersionChoice{publicVersions, knownLocalVersions(), importedVersions} {
		for _, choice := range group {
			if choice.ID != "" && !seen[choice.ID] {
				if identity := localIdentities[choice.ID]; identity != "" {
					choice.Commit = identity
				}
				seen[choice.ID] = true
				versionChoices = append(versionChoices, choice)
			}
		}
	}
	sendMessage.Call(versionCombo, 0x14B, 0, 0) // CB_RESETCONTENT
	selected := -1
	for i, choice := range versionChoices {
		sendMessage.Call(versionCombo, 0x143, 0, ptr(u16(choiceLabel(choice)))) // CB_ADDSTRING
		if choice.ID == desiredID {
			selected = i
		}
	}
	if selected < 0 && chooseFirst && len(versionChoices) > 0 {
		selected = 0
	}
	sendMessage.Call(versionCombo, 0x14E, uintptr(selected), 0) // CB_SETCURSEL, -1 clears it
	versionSelectionChanged()
}
func refreshVersionsAction() { refreshVersions(false) }

func refreshVersions(startup bool) {
	selectedID := ""
	if choice, ok := selectedVersion(); ok {
		selectedID = choice.ID
	}
	candidate = nil
	label(remoteLabel, "Not verified")
	appendLog("Refreshing published versions. Local ZIP choices remain available.")
	start(func() result {
		phase("Loading published Federation War versions", 15)
		c := client()
		if startup {
			c.Timeout = 8 * time.Second
		}
		choices, e := listVersions(c)
		if startup && e != nil {
			post(event{log: e.Error()})
			return result{status: "OFFLINE - REFRESH OR OPEN A LOCAL ZIP"}
		}
		if e != nil {
			return result{err: e}
		}
		return result{versions: choices, loadedVersions: true, selectedID: selectedID, status: "VERSION LIST UPDATED"}
	})
}
func chooseLocalZIP(title string) (string, error) {
	buffer := make([]uint16, 32768)
	filter := utf16.Encode([]rune("Federation War update ZIP (*.zip)\x00*.zip\x00All files (*.*)\x00*.*\x00\x00"))
	directory := lastLocalDirectory
	if directory == "" {
		if exe, e := os.Executable(); e == nil {
			directory = filepath.Dir(exe)
		}
	}
	info := openFileName{Size: uint32(unsafe.Sizeof(openFileName{})), Owner: window, Filter: &filter[0], FilterIndex: 1,
		File: &buffer[0], MaxFile: uint32(len(buffer)), InitialDir: u16(directory), Title: u16(title),
		Flags: 0x80000 | 0x1000 | 0x800 | 0x8 | 0x4, DefaultExt: u16("zip")}
	accepted, _, _ := openFileDialog.Call(uintptr(unsafe.Pointer(&info)))
	runtime.KeepAlive(filter)
	runtime.KeepAlive(buffer)
	if accepted == 0 {
		code, _, _ := commonDialogErr.Call()
		if code != 0 {
			return "", fail("The ZIP file picker could not open (Windows error 0x%x)", code)
		}
		return "", nil
	}
	path := syscall.UTF16ToString(buffer)
	lastLocalDirectory = filepath.Dir(path)
	return path, nil
}
func localChoice(run Run, art Artifact) VersionChoice {
	if run.Tag != "" {
		// Public and locally imported copies of the same reviewed release share one selector row.
		return VersionChoice{ID: "release:" + run.Tag, Name: run.Name, Tag: run.Tag, Commit: run.HeadSHA,
			Channel: run.Source, Summary: run.Summary, Local: true}
	}
	for _, choice := range knownLocalVersions() {
		if choice.Commit == run.HeadSHA {
			return choice
		}
	}
	return VersionChoice{ID: "imported:" + strings.TrimPrefix(art.Digest, "sha256:"), Name: run.Name, Tag: run.Tag,
		Commit: run.HeadSHA, Channel: run.Source, Summary: run.Summary, Local: true}
}
func logPreparedFiles(ps []Payload) {
	var lines []string
	for _, p := range ps {
		lines = append(lines, fmt.Sprintf("  %-11s %s", strings.ToUpper(p.Mode), p.Path))
	}
	post(event{log: fmt.Sprintf("Package and file hashes verified. %d files:\n%s", len(ps), strings.Join(lines, "\n"))})
}
func verifyLocalZIP(path string, chosen VersionChoice, strict bool) {
	root := value(rootEdit)
	candidate = nil
	label(remoteLabel, "Verifying local ZIP…")
	start(func() result {
		r, unlock, e := openRoot(root)
		if e != nil {
			return result{err: e}
		}
		defer unlock()
		st, e := readState(r)
		if e != nil {
			return result{root: r, err: e}
		}
		if id, e := pending(r); e != nil || id != "" {
			return result{root: r, pending: true, err: fail("Recover the interrupted update before opening another package")}
		}
		phase("Reading and verifying the local update ZIP", 30)
		run, art, ps, e := readLocalPackage(path)
		if e != nil {
			return result{root: r, err: e}
		}
		choice := localChoice(run, art)
		if strict {
			if chosen.Commit != "" && run.HeadSHA != chosen.Commit || chosen.Tag != "" && run.Tag != chosen.Tag {
				return result{root: r, err: fail("This ZIP is a different version. Choose the %s ZIP, or use OPEN LOCAL ZIP to select it as another version.", chosen.Name)}
			}
			if strings.HasPrefix(chosen.ID, "imported:") && chosen.ID != choice.ID {
				return result{root: r, err: fail("The selected local ZIP changed. Use OPEN LOCAL ZIP to review the changed package.")}
			}
			choice = chosen
		}
		post(event{log: versionDisplay(run.Tag, run.HeadSHA) + "\n" + sourceDisplay(run)})
		logPreparedFiles(ps)
		note := compatibilityNote(r, st, run)
		if note != "" {
			post(event{log: note})
		}
		phase("Local package verified", 90)
		status := "LOCAL VERSION READY TO INSTALL"
		observed, observeError := observedInstalledState(r, st)
		if observeError == nil && installedCandidate(observed, run, art) {
			status = "SELECTED VERSION IS ALREADY INSTALLED"
		}
		return result{root: r, state: st, candidate: &prepared{Root: r, Run: run, Artifact: art, Payload: ps, ChoiceID: choice.ID, State: st, Compatibility: note},
			selectedID: choice.ID, localPath: path, status: status}
	})
}
func openLocalZIPAction() {
	path, e := chooseLocalZIP("Open a Federation War update ZIP")
	if e != nil {
		alert(e.Error())
		return
	}
	if path != "" {
		verifyLocalZIP(path, VersionChoice{}, false)
	}
}

func checkAction() {
	choice, ok := selectedVersion()
	if !ok {
		return
	}
	if choice.Local || localPaths[choice.ID] != "" {
		path := localPaths[choice.ID]
		if path == "" {
			var e error
			path, e = chooseLocalZIP("Open " + choice.Name + " update ZIP")
			if e != nil {
				alert(e.Error())
				return
			}
			if path == "" {
				return
			}
		}
		verifyLocalZIP(path, choice, true)
		return
	}
	root := value(rootEdit)
	candidate = nil
	label(remoteLabel, "Verifying selected version…")
	appendLog("Selected public release: " + choice.Name + " / " + choice.Tag)
	start(func() result {
		r, unlock, e := openRoot(root)
		if e != nil {
			return result{err: e}
		}
		defer unlock()
		st, e := readState(r)
		if e != nil {
			return result{root: r, err: e}
		}
		if id, e := pending(r); e != nil || id != "" {
			return result{root: r, pending: true, err: fail("An update was interrupted. Select RECOVER before continuing.")}
		}
		phase("Resolving the selected public release", 8)
		c := client()
		run, a, e := selectVersion(c, choice.Tag)
		if e != nil {
			return result{root: r, err: e}
		}
		post(event{log: fmt.Sprintf("%s | %.2f MB", versionDisplay(run.Tag, run.HeadSHA), float64(a.Size)/1000000)})
		phase("Downloading the selected package", 20)
		last := -1
		b, e := getProgress(c, a.DownloadURL, maxDownload, func(done, total int64) {
			if total <= 0 {
				total = a.Size
			}
			n := 20 + int(55*done/total)
			if n > 75 {
				n = 75
			}
			if n != last {
				last = n
				phase(fmt.Sprintf("Download  %.2f / %.2f MB", float64(done)/1000000, float64(total)/1000000), n)
			}
		})
		if e != nil {
			return result{root: r, err: e}
		}
		phase("Verifying package, manifest and file hashes", 82)
		ps, e := payload(b, run, a)
		if e != nil {
			return result{root: r, err: e}
		}
		logPreparedFiles(ps)
		note := compatibilityNote(r, st, run)
		if note != "" {
			post(event{log: note})
		}
		status := "SELECTED VERSION READY TO INSTALL"
		observed, observeError := observedInstalledState(r, st)
		if observeError == nil && installedCandidate(observed, run, a) {
			status = "SELECTED VERSION IS ALREADY INSTALLED"
		}
		return result{root: r, state: st, candidate: &prepared{Root: r, Run: run, Artifact: a, Payload: ps, ChoiceID: choice.ID, State: st, Compatibility: note}, status: status, selectedID: choice.ID}
	})
}

func installAction() {
	p := preparedForSelection()
	if p == nil {
		return
	}
	message := "Install " + versionDisplay(p.Run.Tag, p.Run.HeadSHA) + "?\n\n" + sourceDisplay(p.Run) +
		"\nClose the game first. Changed files and current campaign saves will receive backups.\nPersonal settings marked PRESERVE will be kept."
	if reviewedPins(p.Run.HeadSHA) != nil {
		message += "\n\nIncludes the D3D11 renderer and NVIDIA DLSS / NGX for compatible NVIDIA GeForce RTX systems. The NVIDIA components are subject to the NVIDIA RTX SDKs license included in FederationWar/Renderer. Review the license linked in the release notes before installing. Choose No if you do not accept these terms."
	}
	confirmedCompatibility := compatibilityNote(p.Root, p.State, p.Run)
	if confirmedCompatibility != "" {
		message += "\n\n" + confirmedCompatibility
	}
	if !confirm(message) {
		return
	}
	start(func() result {
		r, unlock, e := openRoot(p.Root)
		if e != nil {
			return result{err: e}
		}
		defer unlock()
		if id, e := pending(r); e != nil || id != "" {
			return result{root: r, err: fail("Recover the interrupted update before installing")}
		}
		st, e := readState(r)
		if e != nil {
			return result{root: r, err: e}
		}
		if st != p.State {
			return result{root: r, err: fail("The installed version changed after verification. Verify your selection again before installing.")}
		}
		if compatibilityNote(r, st, p.Run) != confirmedCompatibility {
			return result{root: r, err: fail("Campaign compatibility changed after confirmation. Verify your selection again before installing.")}
		}
		phase("Backing up and installing the selected version", 88)
		if e = install(r, p.Payload, p.Run, p.Artifact, st); e != nil {
			return result{root: r, err: e}
		}
		st, e = readState(r)
		updated := *p
		updated.State = st
		return result{root: r, state: st, candidate: &updated, status: "SELECTED VERSION INSTALLED", selectedID: p.ChoiceID, err: e}
	})
}

func rollbackAction(recover bool) {
	root := value(rootEdit)
	if !confirm("Restore the files changed by the last update?\nCurrent saved games will be preserved.\nThis does not convert expanded campaign saves for older runtimes.\nSaving a campaign in an older runtime can discard COMM data or the ten new Veteran Honors awards. Keep a compatible campaign checkpoint.") {
		return
	}
	candidate = nil
	start(func() result {
		r, unlock, e := openRoot(root)
		if e != nil {
			return result{err: e}
		}
		defer unlock()
		st, e := readState(r)
		if e != nil {
			return result{root: r, err: e}
		}
		id, e := pending(r)
		if e != nil {
			return result{root: r, err: e}
		}
		if recover {
			if id == "" {
				return result{root: r, err: fail("There is no interrupted update to recover")}
			}
		} else {
			if id != "" {
				return result{root: r, err: fail("Recover the interrupted update first")}
			}
			id = st.Last
			if id == "" {
				return result{root: r, err: fail("There is no backup to restore")}
			}
		}
		if e = gameClosed(); e != nil {
			return result{root: r, err: e}
		}
		phase("Restoring the previous files", 60)
		if !recover {
			if e = writeAtomic(filepath.Join(r, app, "pending"), []byte(id)); e != nil {
				return result{root: r, err: e}
			}
		}
		if e = restore(r, id, recover); e != nil {
			if !recover && strings.Contains(e.Error(), "rollback cancelled") {
				os.Remove(filepath.Join(r, app, "pending"))
			}
			return result{root: r, err: e}
		}
		st, e = readState(r)
		return result{root: r, state: st, status: "RESTORE COMPLETED", err: e}
	})
}
func selectRoot() {
	b := make([]uint16, 260)
	bi := browseInfo{Owner: window, DisplayName: &b[0], Title: u16("Select your existing Starship Troopers game folder"), Flags: 0x41}
	pid, _, _ := browseFolder.Call(uintptr(unsafe.Pointer(&bi)))
	if pid == 0 {
		return
	}
	defer freeMem.Call(pid)
	out := make([]uint16, 260)
	v, _, _ := pathFromID.Call(pid, uintptr(unsafe.Pointer(&out[0])))
	if v != 0 {
		label(rootEdit, syscall.UTF16ToString(out))
		refresh()
		appendLog("Game folder selected.")
	}
}
func onCommand(id, notification int) {
	if id == idVersion && notification == 1 { // CBN_SELCHANGE
		if !busy && uiReady {
			versionSelectionChanged()
		}
		return
	}
	if id == idRoot && notification == 0x300 {
		if !busy && uiReady {
			refresh()
		}
		return
	}
	if notification != 0 || busy {
		return
	}
	switch id {
	case idBrowse:
		selectRoot()
	case idRefresh:
		refreshVersionsAction()
	case idLocalZIP:
		openLocalZIPAction()
	case idCheck:
		checkAction()
	case idInstall:
		installAction()
	case idRollback:
		rollbackAction(false)
	case idRecover:
		rollbackAction(true)
	case idOpenRun:
		if p := preparedForSelection(); p != nil && p.Run.HTMLURL != "" {
			shellOpen(p.Run.HTMLURL)
		}
	case idOpenBackup:
		if r, e := validateRoot(value(rootEdit)); e == nil {
			shellOpen(filepath.Join(r, app, "backups"))
		}
	case idLaunch:
		r, e := validateRoot(value(rootEdit))
		if e != nil {
			alert(e.Error())
			return
		}
		if id, e := pending(r); e != nil || id != "" {
			alert("Recover the interrupted update before launching the game.")
			return
		}
		if e = gameClosed(); e != nil {
			alert(e.Error())
			return
		}
		c, e := gameCommand(r)
		if e != nil {
			alert(e.Error())
			return
		}
		if e = c.Start(); e != nil {
			alert(e.Error())
			return
		}
		go c.Wait()
		if filepath.Base(c.Path) == displayLauncher {
			appendLog("Opened restta-launcher.exe. Choose Play to apply your display settings.")
		} else {
			appendLog("Direct launch: " + filepath.Base(c.Path) + " (re-stta settings dialog unavailable).")
		}
	}
}
func buildUI() {
	brushBG = brush(colBG)
	brushPanel = brush(colPanel)
	brushEdit = brush(colEdit)
	brushLine = brush(colLine)
	fontBody = font(-16, 400, "Segoe UI")
	fontSmall = font(-13, 500, "Segoe UI")
	fontTitle = font(-32, 750, "Bahnschrift")
	fontButton = font(-15, 700, "Segoe UI")
	fontMono = font(-13, 400, "Consolas")
	txt("EXISTING GAME FOLDER  /  RE-STTA 0.3.2", 28, 106, 800, 22, fontSmall)
	rootEdit = edit(initialRoot(), idRoot, 28, 131, 695, 33, 0x80, fontBody)
	button(idBrowse, "BROWSE…", 735, 130, 137, 35)
	txt("CHOOSE A VERSION", 28, 179, 560, 20, fontSmall)
	versionCombo = mk("COMBOBOX", "", idVersion, 28, 202, 695, 220, wsTabstop|wsVScroll|0x3, 0, fontBody)
	sendMessage.Call(versionCombo, 0x153, ^uintptr(0), uintptr(scaleCoord(26))) // CB_SETITEMHEIGHT selection field
	button(idRefresh, "REFRESH LIST", 735, 201, 137, 35)
	versionSummaryLabel = txt("Refresh public versions or open a local update ZIP.", 28, 245, 844, 40, fontSmall)
	installedHeader = txt("INSTALLED VERSION", 42, 302, 365, 18, fontSmall)
	installedLabel = txt("—", 42, 325, 365, 26, fontBody)
	remoteHeader = txt("VERIFIED PACKAGE", 465, 302, 390, 18, fontSmall)
	remoteLabel = txt("Not verified", 465, 325, 390, 26, fontBody)
	button(idCheck, "01   VERIFY SELECTED", 28, 371, 263, 45)
	button(idInstall, "02   INSTALL SELECTED", 303, 371, 280, 45)
	button(idLaunch, "03   START RE-STTA", 595, 371, 277, 45)
	statusLabel = txt("READY", 28, 430, 844, 24, fontButton)
	progressLabel = txt("Choose a version, then verify its package", 28, 477, 844, 21, fontSmall)
	txt("UPDATE LOG", 28, 507, 420, 21, fontSmall)
	button(idOpenRun, "RELEASE", 753, 500, 119, 30)
	logEdit = edit("", 0, 28, 535, 844, 99, 0x4|0x800|0x40|wsVScroll, fontMono)
	sendMessage.Call(logEdit, 0xC5, 60000, 0)
	button(idRollback, "ROLLBACK", 28, 646, 145, 36)
	button(idRecover, "RECOVER", 183, 646, 145, 36)
	button(idOpenBackup, "OPEN BACKUPS", 338, 646, 180, 36)
	button(idLocalZIP, "OPEN LOCAL ZIP…", 528, 646, 200, 36)
	txt("PUBLIC RELEASES + LOCAL BUILDS", 28, 705, 355, 19, fontSmall)
	txt("Choose a version. Verify it. Install when ready.", 395, 705, 477, 19, fontSmall)
	txt("Saves and personal settings are preserved. Older builds may need an older compatible save.", 28, 730, 844, 19, fontSmall)
	uiReady = true
	rebuildVersionChoices("", false)
	appendLog("Federation War version browser / re-stta 0.3.2. No game files have been changed.")
	refresh()
}

func applyResult(input *result) {
	r := *input
	if r.err == nil && r.loadedVersions {
		publicVersions = r.versions
		rebuildVersionChoices(r.selectedID, true)
	}
	if r.err == nil && r.candidate != nil {
		actual, e := validateRoot(value(rootEdit))
		if e != nil || !strings.EqualFold(actual, r.candidate.Root) {
			r.err = fail("The game folder changed. Verify the selected package again.")
		} else if st, e := readState(actual); e != nil || st != r.candidate.State {
			r.err = fail("The installed version changed. Verify the selected package again.")
		} else if r.localPath != "" {
			choice := localChoice(r.candidate.Run, r.candidate.Artifact)
			choice.ID = r.candidate.ChoiceID
			known := false
			for _, current := range append(knownLocalVersions(), importedVersions...) {
				if current.ID == choice.ID {
					known = true
					break
				}
			}
			if !known {
				importedVersions = append(importedVersions, choice)
			}
			localPaths[choice.ID] = r.localPath
			localIdentities[choice.ID] = r.candidate.Run.HeadSHA
			rebuildVersionChoices(choice.ID, false)
		} else if chosen, ok := selectedVersion(); !ok || chosen.ID != r.candidate.ChoiceID {
			r.err = fail("The selected version changed. Verify the new selection before installing.")
		}
	}
	candidate = r.candidate
	if r.err != nil {
		candidate = nil
		appendLog("ERROR: " + r.err.Error())
		label(statusLabel, "OPERATION DID NOT COMPLETE")
		label(progressLabel, "See the update log for details")
		label(remoteLabel, "Not verified")
		progress = 0
	} else {
		progress = 100
		label(statusLabel, r.status)
		label(progressLabel, "Operation completed")
		appendLog(r.status)
		if candidate != nil {
			kind := "Public release"
			if strings.HasPrefix(candidate.Run.Source, "local-") {
				kind = "Local ZIP"
			}
			label(remoteLabel, fmt.Sprintf("%s / %s / %.2f MB", kind, short(candidate.Run.HeadSHA), float64(candidate.Artifact.Size)/1e6))
		} else {
			label(remoteLabel, "Not verified")
		}
	}
	setBusy(false)
	if r.err != nil {
		alert(r.err.Error())
	}
}

func paintWindow(dc, h uintptr) {
	var client rect
	getClientRect.Call(h, uintptr(unsafe.Pointer(&client)))
	rectFill(dc, client, brushBG)
	colorRect(dc, scaleRect(rect{0, 0, 900, 91}), rgb(31, 43, 61))
	colorRect(dc, scaleRect(rect{0, 0, 7, 91}), colGold)
	drawFederationEmblem(dc, scaleRect(rect{26, 12, 91, 77}))
	drawString(dc, "FEDERATION WAR", scaleRect(rect{108, 15, 640, 56}), fontTitle, colText, 0x20)
	drawString(dc, "MOBILE INFANTRY  //  DEPLOYMENT COMMAND", scaleRect(rect{110, 57, 646, 78}), fontSmall, colGold, 0x20)
	drawString(dc, "[ VERSION SELECTOR ]", scaleRect(rect{675, 19, 872, 43}), fontButton, colGold, 0x22)
	drawString(dc, "FW UPDATER  /  v"+updaterVersion, scaleRect(rect{675, 48, 872, 70}), fontSmall, colMuted, 0x22)
	colorRect(dc, scaleRect(rect{0, 89, 900, 91}), rgb(119, 139, 160))
	colorRect(dc, scaleRect(rect{0, 91, 900, 93}), colLine)
	for _, r := range []rect{{28, 293, 437, 361}, {451, 293, 872, 361}} {
		rectFill(dc, scaleRect(r), brushPanel)
		outline(dc, scaleRect(r), brushLine)
		colorRect(dc, scaleRect(rect{r.L, r.T, r.L + 3, r.B}), colGold)
	}
	colorRect(dc, scaleRect(rect{28, 458, 872, 471}), colEdit)
	outline(dc, scaleRect(rect{28, 458, 872, 471}), brushLine)
	if progress > 0 {
		colorRect(dc, scaleRect(rect{30, 460, 30 + int32(840*progress/100), 469}), colGold)
	}
	colorRect(dc, scaleRect(rect{28, 694, 872, 695}), colLine)
}

func wndProc(h uintptr, m uint32, w, l uintptr) uintptr {
	switch m {
	case wmCommand:
		onCommand(int(w&0xffff), int((w>>16)&0xffff))
		return 0
	case wmApp:
		for {
			select {
			case e := <-events:
				if e.log != "" {
					appendLog(e.log)
				}
				if e.phase != "" {
					progress = e.progress
					label(progressLabel, e.phase)
					label(statusLabel, "WORKING")
					invalidate.Call(h, 0, 0)
				}
				if e.done != nil {
					applyResult(e.done)
				}
			default:
				return 0
			}
		}
	case wmColorEdit, wmColorStatic, 0x134: // WM_CTLCOLORLISTBOX
		setBkMode.Call(w, 2)
		if l == logEdit || l == rootEdit || l == versionCombo {
			setTextColor.Call(w, colText)
			setBkColor.Call(w, colEdit)
			return brushEdit
		}
		setTextColor.Call(w, colMuted)
		setBkColor.Call(w, colBG)
		if l == installedLabel || l == remoteLabel || l == installedHeader || l == remoteHeader {
			if l == installedHeader || l == remoteHeader {
				setTextColor.Call(w, colMuted)
			} else {
				setTextColor.Call(w, colText)
			}
			setBkColor.Call(w, colPanel)
			return brushPanel
		}
		if l == statusLabel {
			setTextColor.Call(w, colGold)
		}
		if l == progressLabel {
			setTextColor.Call(w, colGreen)
		}
		return brushBG
	case wmDrawItem:
		if l == 0 {
			break
		}
		d := nativeDrawItem(l)
		if d.CtlType != 4 {
			break
		}
		r := d.Rc
		bg := rgb(40, 54, 72)
		fg := colText
		line := brushLine
		if int(d.CtlID) == primaryID {
			bg = colGold
			fg = colBG
		}
		if d.ItemState&4 != 0 {
			bg = rgb(29, 36, 47)
			fg = rgb(105, 121, 145)
		} else if d.ItemState&1 != 0 {
			bg = rgb(68, 96, 123)
			fg = colText
		}
		colorRect(d.DC, r, bg)
		outline(d.DC, r, line)
		if d.ItemState&4 == 0 {
			colorRect(d.DC, rect{r.L + 2, r.T + 2, r.R - 2, r.T + 3}, rgb(124, 146, 171))
			colorRect(d.DC, rect{r.L + 2, r.B - 3, r.R - 2, r.B - 2}, rgb(13, 21, 34))
		}
		drawString(d.DC, value(d.Hwnd), r, fontButton, fg, 0x25)
		if d.ItemState&0x10 != 0 {
			rr := rect{r.L + 4, r.T + 4, r.R - 4, r.B - 4}
			focusRect.Call(d.DC, uintptr(unsafe.Pointer(&rr)))
		}
		return 1
	case wmPrintClient:
		if w != 0 {
			paintWindow(w, h)
		}
		return 0
	case wmPaint:
		var ps paintStruct
		dc, _, _ := beginPaint.Call(h, uintptr(unsafe.Pointer(&ps)))
		paintWindow(dc, h)
		endPaint.Call(h, uintptr(unsafe.Pointer(&ps)))
		return 0
	case wmClose:
		if busy {
			alert("An operation is in progress. Wait for it to finish before closing the updater.")
			return 0
		}
		destroyWindow.Call(h)
		return 0
	case wmDestroy:
		postQuit.Call(0)
		return 0
	}
	v, _, _ := defWindow.Call(h, uintptr(m), w, l)
	return v
}
func createMainWindow() error {
	inst, _, _ := getModule.Call(0)
	mainInstance = inst
	cursor, _, _ := loadCursor.Call(0, 32512)
	largeFederationIcon = loadFederationIcon(32)
	smallFederationIcon = loadFederationIcon(16)
	class := u16(mainWindowClass)
	wc := wndClass{Size: uint32(unsafe.Sizeof(wndClass{})), Style: 3, Proc: wndProcPtr, Inst: inst,
		Icon: largeFederationIcon, Cursor: cursor, Name: class, SmallIcon: smallFederationIcon}
	if a, _, e := registerClass.Call(uintptr(unsafe.Pointer(&wc))); a == 0 {
		return e
	}
	sw, _, _ := getMetrics.Call(0)
	sh, _, _ := getMetrics.Call(1)
	work := rect{0, 0, int32(sw), int32(sh)}
	systemParameters.Call(0x30, 0, uintptr(unsafe.Pointer(&work)), 0) // SPI_GETWORKAREA
	uiScale = math.Min(1, math.Min(float64(work.R-work.L-32)/900, float64(work.B-work.T-72)/760))
	if uiScale <= 0 {
		uiScale = 1
	}
	style := uintptr(0x02CA0000)
	r := scaleRect(rect{0, 0, 900, 760})
	adjustRect.Call(uintptr(unsafe.Pointer(&r)), style, 0, 0)
	ww, hh := int(r.R-r.L), int(r.B-r.T)
	x, y := int(work.L)+(int(work.R-work.L)-ww)/2, int(work.T)+(int(work.B-work.T)-hh)/2
	if x < int(work.L) {
		x = int(work.L)
	}
	if y < int(work.T) {
		y = int(work.T)
	}
	var e error
	window, _, e = createWindow.Call(0, ptr(class), ptr(u16("Federation War | Version Selector")), style,
		uintptr(x), uintptr(y), uintptr(ww), uintptr(hh), 0, 0, inst, 0)
	if window == 0 {
		return e
	}
	buildUI()
	return nil
}
func releaseUIResources() {
	for _, handle := range []uintptr{brushBG, brushPanel, brushEdit, brushLine, fontBody, fontSmall, fontTitle, fontButton, fontMono} {
		if handle != 0 {
			deleteObject.Call(handle)
		}
	}
	releaseFederationEmblems()
	unregisterClass.Call(ptr(u16(mainWindowClass)), mainInstance)
	destroyFederationIcon(largeFederationIcon)
	destroyFederationIcon(smallFederationIcon)
	largeFederationIcon, smallFederationIcon = 0, 0
	uiReady = false
}
func main() {
	runtime.LockOSThread()
	oleInitialize.Call(0)
	defer oleUninitialize.Call()
	if e := createMainWindow(); e != nil {
		messageBox.Call(0, ptr(u16(e.Error())), ptr(u16("FW Updater")), 0x10)
		releaseUIResources()
		return
	}
	defer releaseUIResources()
	showWindow.Call(window, 1)
	updateWindow.Call(window)
	setFocus.Call(controls[idRefresh])
	refreshVersions(true)
	var ms msg
	for {
		n, _, _ := getMessage.Call(uintptr(unsafe.Pointer(&ms)), 0, 0, 0)
		if int32(n) <= 0 {
			break
		}
		if v, _, _ := isDialogMessage.Call(window, uintptr(unsafe.Pointer(&ms))); v == 0 {
			translateMessage.Call(uintptr(unsafe.Pointer(&ms)))
			dispatchMessage.Call(uintptr(unsafe.Pointer(&ms)))
		}
	}
}
