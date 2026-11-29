// bands: find camera frames that differ from their neighbours (flashes, stripes). For each JPEG/PNG in a directory
// (sorted by name = time), the mean brightness of N vertical bands (the OnePlus lies sideways in the camera picture,
// so a stripe across its screen is a vertical band here). Prints, per frame, the band that differs most from the
// average of the frames before and after, and how much.
//   swiftc -O -o bands bands.swift && ./bands <dir> [bands]
import AppKit
import CoreGraphics

let args = CommandLine.arguments
guard args.count >= 2 else { print("usage: bands <dir> [bands]"); exit(2) }
let dir = args[1]
let nb = args.count > 2 ? Int(args[2]) ?? 48 : 48
let files = (try? FileManager.default.contentsOfDirectory(atPath: dir))?.filter { $0.hasSuffix(".jpg") || $0.hasSuffix(".png") }.sorted() ?? []

func profile(_ path: String) -> [Double]? {
    guard let img = NSImage(contentsOfFile: path), let cg = img.cgImage(forProposedRect: nil, context: nil, hints: nil) else { return nil }
    let w = 320, h = 180   // downscale first: enough for bands, fast
    var px = [UInt8](repeating: 0, count: w * h * 4)
    guard let ctx = CGContext(data: &px, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4,
                              space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { return nil }
    ctx.interpolationQuality = .medium
    ctx.draw(cg, in: CGRect(x: 0, y: 0, width: w, height: h))
    var sums = [Double](repeating: 0, count: nb), counts = [Double](repeating: 0, count: nb)
    for y in 0..<h {
        for x in 0..<w {
            let i = (y * w + x) * 4
            let l = 0.299 * Double(px[i]) + 0.587 * Double(px[i + 1]) + 0.114 * Double(px[i + 2])
            let b = min(nb - 1, x * nb / w)
            sums[b] += l
            counts[b] += 1
        }
    }
    return zip(sums, counts).map { $0 / max($1, 1) }
}

let profs = files.map { profile("\(dir)/\($0)") }
var rows: [(String, Double, Int, Double)] = []
for i in 0..<files.count {
    guard let p = profs[i] else { continue }
    let nbrs = [i - 1, i + 1].filter { $0 >= 0 && $0 < files.count }.compactMap { profs[$0] }
    guard !nbrs.isEmpty else { continue }
    var worst = 0.0, wb = 0
    for b in 0..<nb {
        let ref = nbrs.map { $0[b] }.reduce(0, +) / Double(nbrs.count)
        let d = p[b] - ref
        if abs(d) > abs(worst) { worst = d; wb = b }
    }
    let mean = p.reduce(0, +) / Double(nb)
    rows.append((files[i], worst, wb, mean))
}
for r in rows {
    let flag = abs(r.1) >= 12 ? "  <== differs" : ""
    print(String(format: "%@  mean %5.1f  most different band %2d: %+6.1f%@", r.0, r.3, r.2, r.1, flag))
}
