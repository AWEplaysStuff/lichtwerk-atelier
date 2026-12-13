// Baut die Bilder für die README aus gerenderten Einzelbildern.
// swift Tools/compose.swift <Eingabeordner> <Ausgabeordner>
import AppKit

let args = CommandLine.arguments
let inp = URL(fileURLWithPath: args[1]), out = URL(fileURLWithPath: args[2])
let bg = CGColor(red: 0.055, green: 0.055, blue: 0.063, alpha: 1)

func load(_ name: String) -> CGImage {
    let src = CGImageSourceCreateWithURL(inp.appendingPathComponent(name) as CFURL, nil)!
    return CGImageSourceCreateImageAtIndex(src, 0, nil)!
}

func canvas(_ w: Int, _ h: Int, _ draw: (CGContext) -> Void) -> CGImage {
    let c = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: 0,
                      space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!
    c.setFillColor(bg); c.fill(CGRect(x: 0, y: 0, width: w, height: h))
    c.interpolationQuality = .high
    draw(c)
    return c.makeImage()!
}

func save(_ img: CGImage, _ name: String) {
    let dst = CGImageDestinationCreateWithURL(out.appendingPathComponent(name) as CFURL, "public.jpeg" as CFString, 1, nil)!
    CGImageDestinationAddImage(dst, img, [kCGImageDestinationLossyCompressionQuality: 0.88] as CFDictionary)
    CGImageDestinationFinalize(dst)
}

// Text in Bildkoordinaten (Ursprung unten links)
func text(_ c: CGContext, _ s: String, _ x: CGFloat, _ y: CGFloat, size: CGFloat, alpha: CGFloat = 0.92, pill: Bool = false) {
    let font = NSFont.systemFont(ofSize: size, weight: .medium)
    let str = NSAttributedString(string: s, attributes: [.font: font, .foregroundColor: NSColor(white: 1, alpha: alpha)])
    let line = CTLineCreateWithAttributedString(str)
    let w = CTLineGetTypographicBounds(line, nil, nil, nil)
    if pill {
        let r = CGRect(x: x - size * 0.7, y: y - size * 0.55, width: w + size * 1.4, height: size * 1.9)
        c.setFillColor(CGColor(gray: 0, alpha: 0.45))
        c.addPath(CGPath(roundedRect: r, cornerWidth: r.height / 2, cornerHeight: r.height / 2, transform: nil)); c.fillPath()
    }
    c.textPosition = CGPoint(x: x, y: y)
    CTLineDraw(line, c)
}

// Vorher/Nachher mit feiner Trennlinie wie ein Vergleichsschieber
func split(_ before: String, _ after: String, _ left: String, _ right: String, _ name: String, at f: CGFloat = 0.5) {
    let a = load(before), b = load(after)
    let w = b.width, h = b.height, cut = CGFloat(w) * f
    let img = canvas(w, h) { c in
        c.draw(a, in: CGRect(x: 0, y: 0, width: w, height: h))
        c.saveGState(); c.clip(to: CGRect(x: cut, y: 0, width: CGFloat(w) - cut, height: CGFloat(h)))
        c.draw(b, in: CGRect(x: 0, y: 0, width: w, height: h)); c.restoreGState()
        c.setFillColor(CGColor(gray: 1, alpha: 0.9)); c.fill(CGRect(x: cut - 1.5, y: 0, width: 3, height: CGFloat(h)))
        let s = CGFloat(h) / 42
        text(c, left, s * 1.6, s * 1.4, size: s, pill: true)
        let rw = CTLineGetTypographicBounds(CTLineCreateWithAttributedString(NSAttributedString(string: right, attributes: [.font: NSFont.systemFont(ofSize: s, weight: .medium)])), nil, nil, nil)
        text(c, right, CGFloat(w) - rw - s * 1.6, s * 1.4, size: s, pill: true)
    }
    save(img, name)
}

// Mosaik ohne Beschriftung, dunkle Fugen
func grid(_ names: [String], cols: Int, tileW: Int, gap: Int, _ name: String, labels: [String]? = nil) {
    let first = load(names[0])
    let tileH = Int(Double(tileW) * Double(first.height) / Double(first.width))
    let lab = labels == nil ? 0 : 44
    let rows = (names.count + cols - 1) / cols
    let W = cols * tileW + (cols + 1) * gap, H = rows * (tileH + lab) + (rows + 1) * gap
    let img = canvas(W, H) { c in
        for (i, n) in names.enumerated() {
            let im = load(n), col = i % cols, row = i / cols
            let x = gap + col * (tileW + gap), yTop = gap + row * (tileH + lab + gap)
            let y = H - yTop - tileH
            // auf Kachelformat zuschneiden
            let ar = Double(tileW) / Double(tileH), iar = Double(im.width) / Double(im.height)
            var crop = CGRect(x: 0, y: 0, width: im.width, height: im.height)
            if iar > ar { let cw = Double(im.height) * ar; crop = CGRect(x: (Double(im.width) - cw) / 2, y: 0, width: cw, height: Double(im.height)) }
            else { let ch = Double(im.width) / ar; crop = CGRect(x: 0, y: (Double(im.height) - ch) / 2, width: Double(im.width), height: ch) }
            c.draw(im.cropping(to: crop)!, in: CGRect(x: x, y: y, width: tileW, height: tileH))
            if let l = labels { text(c, l[i], CGFloat(x) + 2, CGFloat(y) - 30, size: 19, alpha: 0.8) }
        }
    }
    save(img, name)
}

// 1:1-Ausschnitt nebeneinander
func crop(_ a: String, _ b: String, _ rect: CGRect, _ left: String, _ right: String, _ name: String) {
    let ia = load(a).cropping(to: rect)!, ib = load(b).cropping(to: rect)!
    let w = Int(rect.width), h = Int(rect.height)
    let img = canvas(2 * w + 6, h) { c in
        c.draw(ia, in: CGRect(x: 0, y: 0, width: w, height: h))
        c.draw(ib, in: CGRect(x: w + 6, y: 0, width: w, height: h))
        text(c, left, 28, 24, size: 24, pill: true)
        text(c, right, CGFloat(w + 6 + 28), 24, size: 24, pill: true)
    }
    save(img, name)
}

split("prag-log.png", "prag-golden.png", "O-Log2 vom Handy", "Goldene Stunde", "titel.jpg", at: 0.42)
split("dom-log.png", "dom-ektar.png", "O-Log2", "Ektar 100", "vergleich-dom.jpg")
split("strand-log.png", "strand-400h.png", "O-Log2", "Fuji Pro 400H", "vergleich-strand.jpg", at: 0.55)
grid(["prag-250d.png", "dom-70er.png", "strand-c200.png", "moewe-winter.png", "schlitten-winter.png",
      "nebel-bleach.png", "meer-noir.png", "dom-ektar.png", "strand-400h.png"], cols: 3, tileW: 760, gap: 8, "looks.jpg")
let names = try! String(contentsOf: inp.appendingPathComponent("names.txt"), encoding: .utf8).split(separator: "\n").map(String.init)
grid((1...18).map { String(format: "all%02d.png", $0) }, cols: 6, tileW: 400, gap: 14, "alle-looks.jpg", labels: names)
crop("korn-aus.png", "korn-an.png", CGRect(x: 1500, y: 620, width: 900, height: 600), "ohne Korn", "Filmkorn 60 %", "korn.jpg")
