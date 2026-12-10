//go:build windows

package main

import (
	"encoding/json"
	"image"
	"image/png"
	"os"
	"path/filepath"
	"runtime"
	"strings"
	"syscall"
	"testing"
	"unsafe"
)

var (
	uiTestIsEnabled   = user32.NewProc("IsWindowEnabled")
	uiTestGetWindow   = user32.NewProc("GetWindow")
	uiTestGetRect     = user32.NewProc("GetWindowRect")
	uiTestMapPoints   = user32.NewProc("MapWindowPoints")
	uiTestGetClass    = user32.NewProc("GetClassNameW")
	uiTestPeek        = user32.NewProc("PeekMessageW")
	uiTestPrintWindow = user32.NewProc("PrintWindow")
	uiTestGetIcon     = user32.NewProc("GetIconInfo")
	uiTestGetObject   = gdi.NewProc("GetObjectW")
	uiTestGDIFlush    = gdi.NewProc("GdiFlush")
	uiTestSaveDC      = gdi.NewProc("SaveDC")
	uiTestRestoreDC   = gdi.NewProc("RestoreDC")
	uiTestViewport    = gdi.NewProc("SetViewportOrgEx")
	uiTestClip        = gdi.NewProc("IntersectClipRect")
)

// OPENFILENAME contains pointer-size alignment gaps. A misplaced field can
// corrupt memory before a user even chooses a ZIP, so verify the SDK layout
// on the actual Windows build without opening an interactive dialog.
func TestWindowsFileDialogAndIconLayouts(t *testing.T) {
	var file openFileName
	actual := []uintptr{unsafe.Sizeof(file), unsafe.Offsetof(file.Owner), unsafe.Offsetof(file.Filter),
		unsafe.Offsetof(file.File), unsafe.Offsetof(file.Flags), unsafe.Offsetof(file.DefaultExt),
		unsafe.Offsetof(file.Reserved), unsafe.Offsetof(file.FlagsEx)}
	want := []uintptr{88, 4, 12, 28, 52, 60, 76, 84}
	iconSize := uintptr(20)
	if unsafe.Sizeof(uintptr(0)) == 8 {
		want = []uintptr{152, 8, 24, 48, 96, 104, 136, 148}
		iconSize = 32
	}
	names := []string{"size", "Owner", "Filter", "File", "Flags", "DefaultExt", "Reserved", "FlagsEx"}
	for i, v := range actual {
		if v != want[i] {
			t.Errorf("OPENFILENAME %s: got %d, want SDK layout %d", names[i], v, want[i])
		}
	}
	if n := unsafe.Sizeof(emblemBitmapHeader{}); n != 40 {
		t.Errorf("BITMAPINFOHEADER: got %d bytes, want 40", n)
	}
	if n := unsafe.Sizeof(emblemIconInfo{}); n != iconSize {
		t.Errorf("ICONINFO: got %d bytes, want %d", n, iconSize)
	}
}

type uiNativeControl struct {
	ID      int    `json:"id,omitempty"`
	Class   string `json:"class"`
	Text    string `json:"text"`
	Rect    rect   `json:"client_rectangle"`
	Enabled bool   `json:"enabled"`
}

func uiControlEnabled(h uintptr) bool {
	r, _, _ := uiTestIsEnabled.Call(h)
	return r != 0
}

func uiAssertEnabled(t *testing.T, id int, want bool) {
	t.Helper()
	h := controls[id]
	if h == 0 {
		t.Fatalf("control %d was not created", id)
	}
	if got := uiControlEnabled(h); got != want {
		t.Errorf("control %d (%s): enabled=%v, want %v", id, value(h), got, want)
	}
}

func uiDrainMessages() {
	var m msg
	for i := 0; i < 2048; i++ {
		ok, _, _ := uiTestPeek.Call(uintptr(unsafe.Pointer(&m)), 0, 0, 0, 1) // PM_REMOVE
		if ok == 0 {
			return
		}
		if m.Message != 0x12 { // WM_QUIT is removed, never dispatched.
			translateMessage.Call(uintptr(unsafe.Pointer(&m)))
			dispatchMessage.Call(uintptr(unsafe.Pointer(&m)))
		}
	}
}

func uiSelect(t *testing.T, id string, notify bool) {
	t.Helper()
	for index, choice := range versionChoices {
		if choice.ID == id {
			sendMessage.Call(versionCombo, 0x14E, uintptr(index), 0) // CB_SETCURSEL
			if notify {
				sendMessage.Call(window, wmCommand, uintptr(idVersion)|(1<<16), versionCombo)
			}
			return
		}
	}
	t.Fatalf("version %q missing from native combobox", id)
}

func uiNativeLayout(t *testing.T) (rect, []uiNativeControl) {
	t.Helper()
	var client rect
	if ok, _, e := getClientRect.Call(window, uintptr(unsafe.Pointer(&client))); ok == 0 {
		t.Fatalf("GetClientRect: %v", e)
	}
	var items []uiNativeControl
	h, _, _ := uiTestGetWindow.Call(window, 5) // GW_CHILD, then GW_HWNDNEXT
	for h != 0 {
		var r rect
		if ok, _, e := uiTestGetRect.Call(h, uintptr(unsafe.Pointer(&r))); ok == 0 {
			t.Fatalf("GetWindowRect: %v", e)
		}
		uiTestMapPoints.Call(0, window, uintptr(unsafe.Pointer(&r)), 2)
		var class [64]uint16
		uiTestGetClass.Call(h, uintptr(unsafe.Pointer(&class[0])), uintptr(len(class)))
		item := uiNativeControl{Class: syscall.UTF16ToString(class[:]), Text: value(h), Rect: r, Enabled: uiControlEnabled(h)}
		for id, candidateHandle := range controls {
			if candidateHandle == h {
				item.ID = id
				break
			}
		}
		if r.L < 0 || r.T < 0 || r.R > client.R || r.B > client.B || r.L >= r.R || r.T >= r.B {
			t.Errorf("%s %q outside client %v: %v", item.Class, item.Text, client, r)
		}
		items = append(items, item)
		h, _, _ = uiTestGetWindow.Call(h, 2)
	}
	if len(items) < 20 {
		t.Fatalf("only %d native controls created", len(items))
	}
	for i, a := range items {
		for _, b := range items[i+1:] {
			if a.Rect.L < b.Rect.R && b.Rect.L < a.Rect.R && a.Rect.T < b.Rect.B && b.Rect.T < a.Rect.B {
				t.Errorf("native controls overlap: %s %q %v and %s %q %v", a.Class, a.Text, a.Rect, b.Class, b.Text, b.Rect)
			}
		}
	}
	return client, items
}

func uiCheckIcon(t *testing.T, handle uintptr, size int32) {
	t.Helper()
	if handle == 0 {
		t.Fatalf("%dpx Federation icon was not created", size)
	}
	var info emblemIconInfo
	if ok, _, e := uiTestGetIcon.Call(handle, uintptr(unsafe.Pointer(&info))); ok == 0 {
		t.Fatalf("GetIconInfo(%d): %v", size, e)
	}
	defer deleteObject.Call(info.Mask)
	defer deleteObject.Call(info.Color)
	var bitmap struct {
		Type, Width, Height, WidthBytes int32
		Planes, Bits                    uint16
		Pixels                          uintptr
	}
	if ok, _, e := uiTestGetObject.Call(info.Color, unsafe.Sizeof(bitmap), uintptr(unsafe.Pointer(&bitmap))); ok == 0 {
		t.Fatalf("GetObject(icon bitmap): %v", e)
	}
	if info.Icon != 1 || bitmap.Width != size || bitmap.Height != size || bitmap.Bits != 32 {
		t.Errorf("incorrect native icon: icon=%d, bitmap=%+v, expected %dx%d 32bpp", info.Icon, bitmap, size, size)
	}
}

// Render the parent client and each actual child HWND independently. Passing
// WM_PRINT to the top-level window can offset its children by the non-client
// frame even when PRF_NONCLIENT is absent. An explicit child viewport avoids
// that offset while retaining the controls' native borders, fonts and paint.
func uiPrintClientFallback(t *testing.T, dc uintptr) {
	t.Helper()
	sendMessage.Call(window, wmPrintClient, dc, 0x04)
	h, _, _ := uiTestGetWindow.Call(window, 5)
	for h != 0 {
		var r rect
		if ok, _, e := uiTestGetRect.Call(h, uintptr(unsafe.Pointer(&r))); ok == 0 {
			t.Fatalf("GetWindowRect for native capture: %v", e)
		}
		uiTestMapPoints.Call(0, window, uintptr(unsafe.Pointer(&r)), 2)
		saved, _, e := uiTestSaveDC.Call(dc)
		if saved == 0 {
			t.Fatalf("SaveDC for native control capture: %v", e)
		}
		uiTestViewport.Call(dc, uintptr(r.L), uintptr(r.T), 0)
		uiTestClip.Call(dc, 0, 0, uintptr(r.R-r.L), uintptr(r.B-r.T))
		// PRF_CHECKVISIBLE | NONCLIENT | CLIENT | ERASEBKGND | CHILDREN.
		sendMessage.Call(h, 0x317, dc, 0x1f)
		uiTestRestoreDC.Call(dc, saved)
		h, _, _ = uiTestGetWindow.Call(h, 2)
	}
}

func uiCheckCaptureAlignment(t *testing.T, img *image.NRGBA) {
	t.Helper()
	for _, id := range []int{idBrowse, idInstall, idLocalZIP} {
		var r rect
		uiTestGetRect.Call(controls[id], uintptr(unsafe.Pointer(&r)))
		uiTestMapPoints.Call(0, window, uintptr(unsafe.Pointer(&r)), 2)
		for _, p := range []point{{(r.L + r.R) / 2, r.T}, {r.L, (r.T + r.B) / 2}, {(r.L + r.R) / 2, r.B - 1}} {
			pixel := img.NRGBAAt(int(p.X), int(p.Y))
			if pixel.R != byte(colLine) || pixel.G != byte(colLine>>8) || pixel.B != byte(colLine>>16) {
				t.Errorf("native capture shifted or clipped control %d: border at client (%d,%d) is %v, want RGB(%d,%d,%d)",
					id, p.X, p.Y, pixel, byte(colLine), byte(colLine>>8), byte(colLine>>16))
				break
			}
		}
	}
}

// The bitmap is rendered by the production WndProc and native child controls.
// No HTML reconstruction, generated preview, or game asset is involved.
func uiCaptureClient(t *testing.T) *image.NRGBA {
	t.Helper()
	showWindow.Call(window, 4) // SW_SHOWNOACTIVATE
	updateWindow.Call(window)
	uiDrainMessages()
	var r rect
	getClientRect.Call(window, uintptr(unsafe.Pointer(&r)))
	width, height := int(r.R-r.L), int(r.B-r.T)
	if width < 100 || height < 100 {
		t.Fatalf("invalid native capture size %dx%d", width, height)
	}
	dc, _, e := emblemCreateDC.Call(0)
	if dc == 0 {
		t.Fatalf("CreateCompatibleDC: %v", e)
	}
	defer emblemDeleteDC.Call(dc)
	header := emblemBitmapHeader{Size: 40, Width: int32(width), Height: -int32(height), Planes: 1, Bits: 32}
	var bits uintptr
	bitmap, _, e := emblemCreateDIB.Call(dc, uintptr(unsafe.Pointer(&header)), 0, uintptr(unsafe.Pointer(&bits)), 0, 0)
	if bitmap == 0 || bits == 0 {
		t.Fatalf("CreateDIBSection: %v", e)
	}
	defer deleteObject.Call(bitmap)
	old, _, _ := selectObject.Call(dc, bitmap)
	defer selectObject.Call(dc, old)
	colorRect(dc, r, rgb(255, 0, 255))
	saved, _, e := uiTestSaveDC.Call(dc)
	if saved == 0 {
		t.Fatalf("SaveDC before PrintWindow: %v", e)
	}
	printed, _, printErr := uiTestPrintWindow.Call(window, dc, 1) // PW_CLIENTONLY
	uiTestRestoreDC.Call(dc, saved)
	if printed == 0 {
		uiPrintClientFallback(t, dc)
		t.Logf("PrintWindow unavailable (%v); rendered native controls at their client coordinates", printErr)
	}
	uiTestGDIFlush.Call()
	pixels := make([]byte, width*height*4)
	copyNativeMemory.Call(uintptr(unsafe.Pointer(&pixels[0])), bits, uintptr(len(pixels)))
	result := image.NewNRGBA(image.Rect(0, 0, width, height))
	colors := map[uint32]bool{}
	for i := 0; i < len(pixels); i += 4 {
		result.Pix[i], result.Pix[i+1], result.Pix[i+2], result.Pix[i+3] = pixels[i+2], pixels[i+1], pixels[i], 255
		colors[uint32(pixels[i])|uint32(pixels[i+1])<<8|uint32(pixels[i+2])<<16] = true
	}
	runtime.KeepAlive(pixels)
	if len(colors) < 80 {
		t.Fatalf("native capture has only %d colors; window was not painted", len(colors))
	}
	gold := 0
	for y := scaleCoord(12); y < scaleCoord(77); y++ {
		for x := scaleCoord(26); x < scaleCoord(91); x++ {
			p := result.NRGBAAt(x, y)
			if p.R > 130 && p.G > 80 && int(p.R)-int(p.B) > 40 && int(p.G)-int(p.B) > 20 {
				gold++
			}
		}
	}
	if gold < 30 {
		t.Fatalf("Federation emblem is missing from native capture (%d gold pixels)", gold)
	}
	uiCheckCaptureAlignment(t, result)
	return result
}

func uiWritePNG(t *testing.T, directory, name string, img image.Image) {
	t.Helper()
	f, e := os.Create(filepath.Join(directory, name))
	if e != nil {
		t.Fatal(e)
	}
	encodeErr := png.Encode(f, img)
	closeErr := f.Close()
	if encodeErr != nil {
		t.Fatal(encodeErr)
	}
	if closeErr != nil {
		t.Fatal(closeErr)
	}
}

// Keep all live HWND work on one OS thread. Subtests run on other goroutines
// and could deadlock SendMessage against an owner thread awaiting t.Run.
func TestNativeVersionBrowserSelectionAndPreview(t *testing.T) {
	runtime.LockOSThread()
	defer runtime.UnlockOSThread()
	oleInitialize.Call(0)
	defer oleUninitialize.Call()
	if e := createMainWindow(); e != nil {
		releaseUIResources()
		t.Fatalf("create production window: %v", e)
	}
	defer func() {
		busy = false
		destroyWindow.Call(window)
		uiDrainMessages()
		releaseUIResources()
		window = 0
		candidate = nil
	}()
	if title := value(window); title != "Federation War | Version Selector" {
		t.Errorf("unexpected production title %q", title)
	}
	classProc := user32.NewProc("GetClassLongW")
	if unsafe.Sizeof(uintptr(0)) == 8 {
		classProc = user32.NewProc("GetClassLongPtrW")
	}
	for _, icon := range []struct {
		index  int32
		handle uintptr
		size   int32
	}{{-14, largeFederationIcon, 32}, {-34, smallFederationIcon, 16}} {
		got, _, _ := classProc.Call(window, uintptr(icon.index))
		if got != icon.handle {
			t.Errorf("window class icon %d: got %#x, expected %#x", icon.size, got, icon.handle)
		}
		uiCheckIcon(t, icon.handle, icon.size)
	}
	rootA, rootB := makeExistingInstallation(t, false), makeExistingInstallation(t, false)
	label(rootEdit, rootA)
	if currentRoot != rootA || !transactionReady {
		t.Fatalf("valid synthetic game folder not accepted: %q, ready=%v", currentRoot, transactionReady)
	}
	publicVersions = []VersionChoice{
		{ID: "release:v0.1.7", Name: "Veteran Honors", Tag: "v0.1.7", Commit: "384504793c45826e14791a06531e8275a18766d8", Channel: "public-stable", Summary: "Classic medal art, ten veteran awards, commander Fleet Commlink and Harness Mk II."},
		{ID: "release:v0.1.3", Name: "Field Orders", Tag: "v0.1.3", Commit: "a87b64d09eb9047e00c50b367da7381a8cda2c65", Channel: "public-stable", Summary: "Campaign balance and operational refinements."},
	}
	importedVersions = []VersionChoice{publicVersions[0]} // A local copy of a public tag must not duplicate it.
	rebuildVersionChoices(publicVersions[0].ID, true)
	count, _, _ := sendMessage.Call(versionCombo, 0x146, 0, 0) // CB_GETCOUNT
	if want := len(publicVersions) + len(knownLocalVersions()); int(count) != want || len(versionChoices) != want {
		t.Fatalf("deduplicated version list: native=%d, model=%d, want=%d", count, len(versionChoices), want)
	}
	for index, choice := range versionChoices {
		n, _, _ := sendMessage.Call(versionCombo, 0x149, uintptr(index), 0) // CB_GETLBTEXTLEN
		if n > 1024 {
			t.Fatalf("invalid combobox item length %d", n)
		}
		text := make([]uint16, int(n)+1)
		sendMessage.Call(versionCombo, 0x148, uintptr(index), uintptr(unsafe.Pointer(&text[0])))
		if got := syscall.UTF16ToString(text); !strings.Contains(got, choice.Name) || !strings.Contains(got, "[") {
			t.Errorf("native item missing name/source: %q", got)
		}
	}
	uiAssertEnabled(t, idCheck, true)
	uiAssertEnabled(t, idInstall, false)
	choice, ok := selectedVersion()
	if !ok || choice.ID != publicVersions[0].ID {
		t.Fatalf("native selection did not match requested version: %+v", choice)
	}
	preparedFixture := &prepared{Root: rootA, ChoiceID: choice.ID}
	candidate = preparedFixture
	setBusy(false)
	if preparedForSelection() != preparedFixture {
		t.Fatal("matching prepared package rejected")
	}
	uiAssertEnabled(t, idInstall, true)
	uiSelect(t, publicVersions[1].ID, false)
	if preparedForSelection() != nil {
		t.Fatal("stale prepared package survived a selection change before notification")
	}
	setBusy(false)
	uiAssertEnabled(t, idInstall, false)
	uiSelect(t, publicVersions[1].ID, true)
	if candidate != nil {
		t.Fatal("CBN_SELCHANGE did not invalidate verified package")
	}
	uiSelect(t, publicVersions[0].ID, true)
	candidate = preparedFixture
	setBusy(false)
	label(rootEdit, rootB)
	if candidate != nil || currentRoot != rootB {
		t.Fatal("EN_CHANGE did not invalidate prepared package and update game folder")
	}
	uiAssertEnabled(t, idInstall, false)
	label(rootEdit, rootA)
	candidate = preparedFixture
	setBusy(true)
	for _, id := range []int{idBrowse, idRoot, idVersion, idRefresh, idLocalZIP, idCheck, idInstall, idLaunch} {
		uiAssertEnabled(t, id, false)
	}
	// Programmatic edits can still occur while controls are disabled. The
	// final selection/root guard must reject a stale candidate independently.
	label(rootEdit, rootB)
	if preparedForSelection() != nil {
		t.Fatal("busy-state game-folder change bypassed prepared-package guard")
	}
	setBusy(false)
	uiAssertEnabled(t, idVersion, true)
	uiAssertEnabled(t, idRefresh, true)
	uiAssertEnabled(t, idLocalZIP, true)
	uiAssertEnabled(t, idInstall, false)
	label(rootEdit, rootA)
	uiSelect(t, publicVersions[0].ID, true)
	sendMessage.Call(versionCombo, 0x14E, ^uintptr(0), 0)
	versionSelectionChanged()
	if _, ok := selectedVersion(); ok {
		t.Fatal("empty native selection accepted")
	}
	uiAssertEnabled(t, idCheck, false)
	uiAssertEnabled(t, idInstall, false)
	uiSelect(t, publicVersions[0].ID, true)
	client, layout := uiNativeLayout(t)
	if directory := strings.TrimSpace(os.Getenv("FW_UI_ARTIFACTS")); directory != "" {
		if e := os.MkdirAll(directory, 0755); e != nil {
			t.Fatal(e)
		}
		appendLog("Native Windows UI validation fixture. No package downloaded or installed.")
		first := uiCaptureClient(t)
		uiWritePNG(t, directory, "fw-updater-versions.png", first)
		uiSelect(t, "local:a91eb2b4b6ba1d2628df791339e9b5380235dfef", true)
		second := uiCaptureClient(t)
		if hash(first.Pix) == hash(second.Pix) {
			t.Fatal("native screenshots did not change after selecting Fleet Command")
		}
		uiWritePNG(t, directory, "fw-updater-fleet-command.png", second)
		uiWritePNG(t, directory, "federation-emblem-256.png", renderFederationEmblem(256))
		metadata := struct {
			Title       string            `json:"title"`
			Capture     string            `json:"capture"`
			FixtureOnly bool              `json:"fixture_only"`
			Scale       float64           `json:"ui_scale"`
			Client      rect              `json:"client_rectangle"`
			Controls    []uiNativeControl `json:"controls"`
			Versions    []VersionChoice   `json:"versions"`
		}{value(window), "Native Win32 PrintWindow(PW_CLIENTONLY); WM_PRINT fallback uses each child HWND at its client coordinates", true, uiScale, client, layout, versionChoices}
		encoded, e := json.MarshalIndent(metadata, "", "  ")
		if e != nil {
			t.Fatal(e)
		}
		if e = os.WriteFile(filepath.Join(directory, "gui-native-layout.json"), append(encoded, '\n'), 0644); e != nil {
			t.Fatal(e)
		}
		t.Logf("Native Windows screenshots and emblem written to %s (%dx%d, scale %.3f)", directory, client.R, client.B, uiScale)
	}
}
