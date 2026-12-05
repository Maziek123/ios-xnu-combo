// movframes: cut a camgrab recording into JPEG frames (every frame, or every Nth), named by time in ms, so bands and
// the eye can look for tearing frame by frame.
//   swiftc -O -o movframes movframes.swift && ./movframes <in.mov> <outdir> [every_nth] [max_width]
import AVFoundation
import AppKit

let a = CommandLine.arguments
guard a.count >= 3 else { print("usage: movframes <in.mov> <outdir> [every_nth] [max_width]"); exit(2) }
let nth = a.count > 3 ? max(1, Int(a[3]) ?? 1) : 1
let maxW = a.count > 4 ? Int(a[4]) ?? 960 : 960
try? FileManager.default.createDirectory(atPath: a[2], withIntermediateDirectories: true)
let asset = AVURLAsset(url: URL(fileURLWithPath: a[1]))
guard let track = asset.tracks(withMediaType: .video).first, let reader = try? AVAssetReader(asset: asset) else {
    print("movframes: no video in \(a[1])"); exit(3)
}
let out = AVAssetReaderTrackOutput(track: track, outputSettings: [kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_32BGRA])
reader.add(out)
reader.startReading()
let ctx = CIContext()
var i = 0, saved = 0
var t0: Double? = nil
while let sb = out.copyNextSampleBuffer() {
    defer { i += 1 }
    if i % nth != 0 { continue }
    guard let px = CMSampleBufferGetImageBuffer(sb) else { continue }
    let t = CMSampleBufferGetPresentationTimeStamp(sb).seconds
    if t0 == nil { t0 = t }
    var img = CIImage(cvPixelBuffer: px)
    let s = min(1.0, Double(maxW) / img.extent.width)
    if s < 1 { img = img.transformed(by: CGAffineTransform(scaleX: s, y: s)) }
    guard let cg = ctx.createCGImage(img, from: img.extent) else { continue }
    let ms = Int(((t - (t0 ?? t)) * 1000).rounded())
    let path = String(format: "%@/f%06d.jpg", a[2], ms)
    try? NSBitmapImageRep(cgImage: cg).representation(using: .jpeg, properties: [.compressionFactor: 0.85])?
        .write(to: URL(fileURLWithPath: path))
    saved += 1
}
print("movframes: \(saved) frames of \(i) -> \(a[2])")
