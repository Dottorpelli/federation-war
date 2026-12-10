package main

import (
	"image"
	"math"
)

// Authored vector geometry for the Federation eagle and metal roundel. No
// original game texture is embedded or required by the updater. Coordinates
// use a 128-unit canvas; supersampling keeps the small Windows icons legible.
type emblemPoint struct{ x, y float64 }

var federationEagle = []emblemPoint{
	{59, 24}, {69, 24}, {74, 29}, {74, 44},
	{108, 40}, {109, 49}, {103, 53}, {105, 61},
	{99, 62}, {95, 54}, {92, 56}, {92, 68},
	{87, 67}, {85, 58}, {76, 59}, {74, 92},
	{80, 96}, {75, 102}, {71, 102}, {66, 109},
	{61, 105}, {58, 101}, {54, 102}, {50, 96},
	{57, 92}, {57, 59}, {49, 58}, {46, 68},
	{41, 67}, {42, 55}, {37, 53}, {32, 63},
	{26, 61}, {29, 52}, {22, 49}, {21, 40},
	{56, 44}, {56, 35}, {49, 35}, {49, 30}, {58, 30},
}

func inEmblemPolygon(x, y float64) bool {
	inside := false
	j := len(federationEagle) - 1
	for i, p := range federationEagle {
		q := federationEagle[j]
		if (p.y > y) != (q.y > y) && x < (q.x-p.x)*(y-p.y)/(q.y-p.y)+p.x {
			inside = !inside
		}
		j = i
	}
	return inside
}

func emblemEdgeDistance(x, y float64) float64 {
	best := 1e9
	for i, p := range federationEagle {
		q := federationEagle[(i+1)%len(federationEagle)]
		dx, dy := q.x-p.x, q.y-p.y
		t := math.Max(0, math.Min(1, ((x-p.x)*dx+(y-p.y)*dy)/(dx*dx+dy*dy)))
		xd, yd := x-p.x-t*dx, y-p.y-t*dy
		d := xd*xd + yd*yd
		if d < best {
			best = d
		}
	}
	return best
}

func emblemSample(x, y float64) (float64, float64, float64, bool) {
	dx, dy := x-64, y-64
	r2 := dx*dx + dy*dy
	if r2 > 60*60 {
		return 0, 0, 0, false
	}
	light := math.Max(0, math.Min(1, (150-x-y)/115))
	r, g, b := 16+8*light, 24+10*light, 34+13*light
	if r2 > 57*57 {
		r, g, b = 55+85*light, 64+90*light, 74+95*light
	} else if r2 > 51*51 {
		r, g, b = 132+111*light, 139+108*light, 146+105*light
	} else if r2 > 48.5*48.5 {
		r, g, b = 41+55*light, 48+58*light, 58+59*light
	}
	if inEmblemPolygon(x-1.6, y-2.2) {
		r, g, b = 5, 9, 14
	}
	if inEmblemPolygon(x, y) {
		t := math.Max(0, math.Min(1, (y-27)/78))
		r, g, b = 253-87*t, 220-115*t, 132-100*t
		if emblemEdgeDistance(x, y) < 1.6*1.6 {
			r, g, b = 137-49*t, 94-37*t, 31-18*t
		} else if x > 62 && x < 67 && y > 56 && y < 97 {
			r, g, b = 240-28*t, 189-35*t, 83-24*t
		}
	}
	return r, g, b, true
}

func renderFederationEmblem(size int) *image.NRGBA {
	if size < 8 {
		size = 8
	}
	if size > 512 {
		size = 512
	}
	out := image.NewNRGBA(image.Rect(0, 0, size, size))
	const samples = 4
	for y := 0; y < size; y++ {
		for x := 0; x < size; x++ {
			var r, g, b float64
			n := 0
			for sy := 0; sy < samples; sy++ {
				for sx := 0; sx < samples; sx++ {
					px := (float64(x) + (float64(sx)+0.5)/samples) * 128 / float64(size)
					py := (float64(y) + (float64(sy)+0.5)/samples) * 128 / float64(size)
					rr, gg, bb, visible := emblemSample(px, py)
					if visible {
						r, g, b = r+rr, g+gg, b+bb
						n++
					}
				}
			}
			if n != 0 {
				i := out.PixOffset(x, y)
				out.Pix[i], out.Pix[i+1], out.Pix[i+2] = byte(r/float64(n)+0.5), byte(g/float64(n)+0.5), byte(b/float64(n)+0.5)
				out.Pix[i+3] = byte((255*n + samples*samples/2) / (samples * samples))
			}
		}
	}
	return out
}
