//go:build windows

package main

import (
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
	"syscall"
	"time"
	"unsafe"
)

// Native Win32 UI; no WebView, external runtime or network UI assets.
var (
	user32           = syscall.NewLazyDLL("user32.dll")
	gdi              = syscall.NewLazyDLL("gdi32.dll")
	shell            = syscall.NewLazyDLL("shell32.dll")
	ole              = syscall.NewLazyDLL("ole32.dll")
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
	Root     string
	Run      Run
	Artifact Artifact
	Payload  []Payload
}
type result struct {
	root      string
	state     State
	candidate *prepared
	status    string
	pending   bool
	err       error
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
func font(height, weight int, face string) uintptr {
	h, _, _ := createFont.Call(uintptr(height), 0, 0, 0, uintptr(weight), 0, 0, 0, 1, 0, 0, 5, 0, ptr(u16(face)))
	return h
}
func brush(c uintptr) uintptr { h, _, _ := createBrush.Call(c); return h }
func mk(class, s string, id, x, y, w, h int, style, ex, fo uintptr) uintptr {
	a, _, _ := createWindow.Call(ex, ptr(u16(class)), ptr(u16(s)), wsChild|wsVisible|style, uintptr(x), uintptr(y), uintptr(w), uintptr(h), window, uintptr(id), 0, 0)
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
	for _, id := range []int{idRecover, idRollback, idLaunch, idOpenBackup} {
		enabled(controls[id], false)
	}
	if e != nil {
		label(installedLabel, "Existing re-stta installation required")
		label(remoteLabel, "—")
		return
	}
	currentRoot = r
	st, e := readState(r)
	if e != nil {
		label(installedLabel, "Update state could not be read")
		return
	}
	installed := "Build " + short(st.Commit)
	if st.Release != "" {
		installed = st.Release + " / " + short(st.Commit)
	}
	label(installedLabel, installed)
	id, pe := pending(r)
	if pe != nil || id != "" {
		label(statusLabel, "RECOVERY REQUIRED")
		enabled(controls[idRecover], !busy && pe == nil)
	}
	enabled(controls[idRollback], !busy && pe == nil && id == "" && st.Last != "")
	enabled(controls[idLaunch], !busy && pe == nil && id == "")
	enabled(controls[idOpenBackup], !busy && exists(filepath.Join(r, app, "backups")))
}
func setBusy(v bool) {
	busy = v
	for _, id := range []int{idBrowse, idCheck, idInstall, idRollback, idLaunch, idOpenRun, idOpenBackup, idRecover, idRoot} {
		enabled(controls[id], !v)
	}
	if !v {
		stateLabels()
		enabled(controls[idInstall], candidate != nil && candidate.Root == currentRoot)
		enabled(controls[idOpenRun], candidate != nil && candidate.Root == currentRoot)
	}
	invalidate.Call(window, 0, 0)
}
func refresh() {
	candidate = nil
	label(remoteLabel, "—")
	label(statusLabel, "READY")
	label(progressLabel, "Ready to check the public stable channel")
	progress = 0
	setBusy(false)
}
func start(task func() result) {
	if busy {
		return
	}
	setBusy(true)
	go func() { r := task(); post(event{done: &r}) }()
}
func checkAction() {
	root := value(rootEdit)
	candidate = nil
	label(remoteLabel, "Checking…")
	appendLog("Checking public GitHub Releases. Only stable re-stta 0.3.1 updates are accepted.")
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
		if id != "" {
			return result{root: r, pending: true, err: fail("An update was interrupted. Select RECOVER before continuing.")}
		}
		phase("Finding the latest public stable release", 8)
		c := client()
		run, a, e := latest(c)
		if e != nil {
			return result{root: r, err: e}
		}
		post(event{log: fmt.Sprintf("Stable %s | runtime %s | %.2f MB", run.Tag, short(run.HeadSHA), float64(a.Size)/1000000)})
		phase("Downloading the package", 20)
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
		phase("Verifying package, manifest and file SHA-256 hashes", 82)
		ps, e := payload(b, run, a)
		if e != nil {
			return result{root: r, err: e}
		}
		var lines []string
		for _, p := range ps {
			mode := "REPLACE"
			if p.Mode == "preserve" {
				mode = "PRESERVE"
			}
			lines = append(lines, fmt.Sprintf("  %-11s %s", mode, p.Path))
		}
		post(event{log: fmt.Sprintf("Package and manifest hashes verified. %d files:\n%s", len(ps), strings.Join(lines, "\n"))})
		status := "STABLE UPDATE AVAILABLE"
		if installedCandidate(st, run, a) {
			status = "THIS STABLE RELEASE IS ALREADY INSTALLED"
		}
		return result{root: r, state: st, candidate: &prepared{r, run, a, ps}, status: status}
	})
}
func installAction() {
	p := candidate
	if p == nil || p.Root != currentRoot {
		return
	}
	if !confirm("Install stable release " + p.Run.Tag + " (" + short(p.Run.HeadSHA) + ")?\n\nClose the game first. Changed files and existing campaign saves will be backed up.\nExisting personal settings marked PRESERVE will be kept.") {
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
		phase("Backing up and installing the update", 88)
		if e = install(r, p.Payload, p.Run, p.Artifact, st); e != nil {
			return result{root: r, err: e}
		}
		st, e = readState(r)
		return result{root: r, state: st, candidate: p, status: "STABLE UPDATE INSTALLED", err: e}
	})
}
func rollbackAction(recover bool) {
	root := value(rootEdit)
	if !confirm("Restore the files changed by the last update?\nCurrent saved games will be preserved.\nThis does not convert expanded campaign saves for older runtimes.") {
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
	case idCheck:
		checkAction()
	case idInstall:
		installAction()
	case idRollback:
		rollbackAction(false)
	case idRecover:
		rollbackAction(true)
	case idOpenRun:
		if candidate != nil {
			shellOpen(candidate.Run.HTMLURL)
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
		launcher, e := nativeLauncherPath(r)
		if e != nil {
			alert(e.Error())
			return
		}
		c := exec.Command(launcher)
		c.Dir = r
		if e = c.Start(); e != nil {
			alert(e.Error())
			return
		}
		go c.Wait()
		appendLog("STTA launcher started.")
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
	txt("EXISTING GAME FOLDER  /  RE-STTA 0.3.1", 28, 106, 800, 22, fontSmall)
	rootEdit = edit(initialRoot(), idRoot, 28, 131, 695, 33, 0x80, fontBody)
	button(idBrowse, "BROWSE…", 735, 130, 137, 35)
	installedHeader = txt("INSTALLED BUILD", 42, 186, 365, 19, fontSmall)
	installedLabel = txt("—", 42, 210, 365, 26, fontBody)
	remoteHeader = txt("PUBLIC STABLE RELEASE", 465, 186, 390, 19, fontSmall)
	remoteLabel = txt("—", 465, 210, 390, 26, fontBody)
	button(idCheck, "01   CHECK FOR UPDATES", 28, 259, 263, 48)
	button(idInstall, "02   INSTALL UPDATE", 303, 259, 280, 48)
	button(idLaunch, "03   LAUNCH STTA", 595, 259, 277, 48)
	statusLabel = txt("READY", 28, 323, 844, 24, fontButton)
	progressLabel = txt("Ready to check the public stable channel", 28, 371, 844, 21, fontSmall)
	txt("UPDATE LOG", 28, 399, 420, 21, fontSmall)
	button(idOpenRun, "RELEASE", 753, 392, 119, 30)
	logEdit = edit("", 0, 28, 427, 844, 113, 0x4|0x800|0x40|wsVScroll, fontMono)
	sendMessage.Call(logEdit, 0xC5, 60000, 0)
	button(idRollback, "ROLLBACK", 28, 552, 165, 36)
	button(idRecover, "RECOVER", 202, 552, 165, 36)
	button(idOpenBackup, "OPEN BACKUPS", 376, 552, 165, 36)
	txt("PUBLIC STABLE CHANNEL", 28, 602, 260, 19, fontSmall)
	txt("GitHub Releases  /  No account or token required", 294, 602, 578, 19, fontSmall)
	txt("Requires an existing re-stta 0.3.1 installation and your own original game files.", 28, 627, 844, 20, fontSmall)
	txt("Saves, portraits and launcher.ini are preserved. Rollback never replaces current saves.", 28, 648, 844, 19, fontSmall)
	uiReady = true
	appendLog("Federation War public stable channel / re-stta 0.3.1. No game files have been changed.")
	refresh()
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
					r := e.done
					candidate = r.candidate
					if r.err != nil {
						appendLog("ERROR: " + r.err.Error())
						label(statusLabel, "OPERATION DID NOT COMPLETE")
						label(progressLabel, "See the update log for details")
						progress = 0
						label(remoteLabel, "—")
					} else {
						progress = 100
						label(statusLabel, r.status)
						label(progressLabel, "Operation completed")
						appendLog(r.status)
						if candidate != nil {
							label(remoteLabel, fmt.Sprintf("%s / %s / %.2f MB", candidate.Run.Tag, short(candidate.Run.HeadSHA), float64(candidate.Artifact.Size)/1e6))
						} else {
							label(remoteLabel, "—")
						}
					}
					setBusy(false)
					if r.err != nil {
						alert(r.err.Error())
					}
				}
			default:
				return 0
			}
		}
	case wmColorEdit, wmColorStatic:
		setBkMode.Call(w, 2)
		if l == logEdit || l == rootEdit {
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
	case wmPaint:
		var ps paintStruct
		dc, _, _ := beginPaint.Call(h, uintptr(unsafe.Pointer(&ps)))
		var r rect
		getClientRect.Call(h, uintptr(unsafe.Pointer(&r)))
		rectFill(dc, r, brushBG)
		colorRect(dc, rect{0, 0, 900, 91}, rgb(31, 43, 61))
		colorRect(dc, rect{0, 0, 7, 91}, colGold)
		for i := 0; i < 3; i++ {
			y := int32(21 + i*10)
			inset := int32(i * 6)
			colorRect(dc, rect{28 + inset, y, 49, y + 6}, colGold)
			colorRect(dc, rect{62, y, 83 - inset, y + 6}, colGold)
		}
		colorRect(dc, rect{52, 18, 59, 61}, colGold)
		drawString(dc, "FEDERATION WAR", rect{100, 15, 630, 56}, fontTitle, colText, 0x20)
		drawString(dc, "MOBILE INFANTRY  //  SOFTWARE DEPLOYMENT COMMAND", rect{30, 56, 602, 78}, fontSmall, colGold, 0x20)
		drawString(dc, "[ STABLE / 0.3.1 ]", rect{675, 19, 872, 43}, fontButton, colGold, 0x22)
		drawString(dc, "FW UPDATER  /  v"+updaterVersion, rect{675, 48, 872, 70}, fontSmall, colMuted, 0x22)
		colorRect(dc, rect{0, 89, 900, 91}, rgb(119, 139, 160))
		colorRect(dc, rect{0, 91, 900, 93}, colLine)
		for _, q := range []rect{{28, 177, 437, 247}, {451, 177, 872, 247}} {
			rectFill(dc, q, brushPanel)
			outline(dc, q, brushLine)
			colorRect(dc, rect{q.L, q.T, q.L + 3, q.B}, colGold)
		} // panel labels use panel background (handled below for static text)
		colorRect(dc, rect{28, 350, 872, 363}, colEdit)
		outline(dc, rect{28, 350, 872, 363}, brushLine)
		if progress > 0 {
			colorRect(dc, rect{30, 352, 30 + int32(840*progress/100), 361}, colGold)
		}
		colorRect(dc, rect{28, 594, 872, 595}, colLine)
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
func main() {
	runtime.LockOSThread()
	oleInitialize.Call(0)
	defer oleUninitialize.Call()
	inst, _, _ := getModule.Call(0)
	cursor, _, _ := loadCursor.Call(0, 32512)
	ico, _, _ := loadIcon.Call(0, 32512)
	class := u16("FWUpdaterPublicStableV3")
	wc := wndClass{Size: uint32(unsafe.Sizeof(wndClass{})), Style: 3, Proc: wndProcPtr, Inst: inst, Icon: ico, Cursor: cursor, Name: class, SmallIcon: ico}
	a, _, e := registerClass.Call(uintptr(unsafe.Pointer(&wc)))
	if a == 0 {
		messageBox.Call(0, ptr(u16(e.Error())), ptr(u16("FW Updater")), 0x10)
		return
	}
	style := uintptr(0x02CA0000)
	r := rect{0, 0, 900, 676}
	adjustRect.Call(uintptr(unsafe.Pointer(&r)), style, 0, 0)
	sw, _, _ := getMetrics.Call(0)
	sh, _, _ := getMetrics.Call(1)
	ww, hh := int(r.R-r.L), int(r.B-r.T)
	x, y := (int(sw)-ww)/2, (int(sh)-hh)/2
	if x < 0 {
		x = 0
	}
	if y < 0 {
		y = 0
	}
	window, _, e = createWindow.Call(0, ptr(class), ptr(u16("Federation War | Deployment Command")), style, uintptr(x), uintptr(y), uintptr(ww), uintptr(hh), 0, 0, inst, 0)
	if window == 0 {
		messageBox.Call(0, ptr(u16(e.Error())), ptr(u16("FW Updater")), 0x10)
		return
	}
	buildUI()
	showWindow.Call(window, 1)
	updateWindow.Call(window)
	setFocus.Call(controls[idCheck])
	var ms msg
	for {
		n, _, _ := getMessage.Call(uintptr(unsafe.Pointer(&ms)), 0, 0, 0)
		if int32(n) <= 0 {
			break
		}
		v, _, _ := isDialogMessage.Call(window, uintptr(unsafe.Pointer(&ms)))
		if v == 0 {
			translateMessage.Call(uintptr(unsafe.Pointer(&ms)))
			dispatchMessage.Call(uintptr(unsafe.Pointer(&ms)))
		}
	}
	for _, v := range []uintptr{brushBG, brushPanel, brushEdit, brushLine, fontBody, fontSmall, fontTitle, fontButton, fontMono} {
		if v != 0 {
			deleteObject.Call(v)
		}
	}
}
