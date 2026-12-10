//go:build windows

package main

import (
	"runtime"
	"syscall"
	"unsafe"
)

var (
	emblemCreateDIB   = gdi.NewProc("CreateDIBSection")
	emblemCreateDC    = gdi.NewProc("CreateCompatibleDC")
	emblemDeleteDC    = gdi.NewProc("DeleteDC")
	emblemCreateMask  = gdi.NewProc("CreateBitmap")
	emblemAlphaBlend  = syscall.NewLazyDLL("msimg32.dll").NewProc("AlphaBlend")
	emblemCreateIcon  = user32.NewProc("CreateIconIndirect")
	emblemDestroyIcon = user32.NewProc("DestroyIcon")
	emblemBitmaps     = map[int]uintptr{}
)

type emblemBitmapHeader struct {
	Size                   uint32
	Width, Height          int32
	Planes, Bits           uint16
	Compression, ImageSize uint32
	XPixels, YPixels       int32
	Used, Important        uint32
}

type emblemIconInfo struct {
	Icon        int32
	X, Y        uint32
	Mask, Color uintptr
}

func federationBitmap(size int) uintptr {
	img := renderFederationEmblem(size)
	size = img.Bounds().Dx()
	bgra := make([]byte, size*size*4)
	for y := 0; y < size; y++ {
		for x := 0; x < size; x++ {
			r, g, b, a := img.At(x, y).RGBA() // Windows expects premultiplied BGRA.
			i := (y*size + x) * 4
			bgra[i], bgra[i+1], bgra[i+2], bgra[i+3] = byte(b>>8), byte(g>>8), byte(r>>8), byte(a>>8)
		}
	}
	info := emblemBitmapHeader{Size: 40, Width: int32(size), Height: -int32(size), Planes: 1, Bits: 32}
	var bits uintptr
	bmp, _, _ := emblemCreateDIB.Call(0, uintptr(unsafe.Pointer(&info)), 0, uintptr(unsafe.Pointer(&bits)), 0, 0)
	if bmp == 0 || bits == 0 {
		if bmp != 0 {
			deleteObject.Call(bmp)
		}
		return 0
	}
	copyNativeMemory.Call(bits, uintptr(unsafe.Pointer(&bgra[0])), uintptr(len(bgra)))
	runtime.KeepAlive(bgra)
	return bmp
}

func drawFederationEmblem(dc uintptr, bounds rect) {
	size := int(bounds.R - bounds.L)
	if height := int(bounds.B - bounds.T); height < size {
		size = height
	}
	if size < 8 || size > 512 {
		return
	}
	bmp := emblemBitmaps[size]
	if bmp == 0 {
		bmp = federationBitmap(size)
		emblemBitmaps[size] = bmp
	}
	if bmp == 0 {
		return
	}
	mem, _, _ := emblemCreateDC.Call(dc)
	if mem == 0 {
		return
	}
	old, _, _ := selectObject.Call(mem, bmp)
	x := int(bounds.L) + (int(bounds.R-bounds.L)-size)/2
	y := int(bounds.T) + (int(bounds.B-bounds.T)-size)/2
	emblemAlphaBlend.Call(dc, uintptr(x), uintptr(y), uintptr(size), uintptr(size), mem, 0, 0, uintptr(size), uintptr(size), 0x01ff0000)
	selectObject.Call(mem, old)
	emblemDeleteDC.Call(mem)
}

func loadFederationIcon(size int) uintptr {
	if size < 8 || size > 256 {
		return 0
	}
	bmp := federationBitmap(size)
	if bmp == 0 {
		return 0
	}
	defer deleteObject.Call(bmp)
	// An explicit zero AND mask also makes legacy icon fallback deterministic.
	maskBits := make([]byte, ((size+15)/16)*2*size)
	mask, _, _ := emblemCreateMask.Call(uintptr(size), uintptr(size), 1, 1, uintptr(unsafe.Pointer(&maskBits[0])))
	runtime.KeepAlive(maskBits)
	if mask == 0 {
		return 0
	}
	defer deleteObject.Call(mask)
	info := emblemIconInfo{Icon: 1, Mask: mask, Color: bmp}
	icon, _, _ := emblemCreateIcon.Call(uintptr(unsafe.Pointer(&info)))
	return icon
}

func destroyFederationIcon(icon uintptr) {
	if icon != 0 {
		emblemDestroyIcon.Call(icon)
	}
}

func releaseFederationEmblems() {
	for size, bitmap := range emblemBitmaps {
		if bitmap != 0 {
			deleteObject.Call(bitmap)
		}
		delete(emblemBitmaps, size)
	}
}
