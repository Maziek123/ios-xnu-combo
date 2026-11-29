// camgrab: save frames from a Mac camera (default: Iriun, 1080p, else Camo, 720p when free) as JPEG files, to look at the
// phone's screen during a test round without eyes on it.
//   swiftc -O -o camgrab camgrab.swift
//   ./camgrab list                              # cameras macOS offers
//   ./camgrab <outdir> [count] [every_ms] [name] # e.g. ./camgrab logs/cam 10 500
// The first run makes macOS ask for camera access (for the app running it: Terminal or Claude).
import AVFoundation
import AppKit
import CoreImage

func cameras() -> [AVCaptureDevice] {
    var types: [AVCaptureDevice.DeviceType] = [.builtInWideAngleCamera]
    if #available(macOS 10.15, *) { types.append(.externalUnknown) }
    return AVCaptureDevice.DiscoverySession(deviceTypes: types, mediaType: .video, position: .unspecified).devices
}

let args = CommandLine.arguments
if args.count < 2 {
    print("usage: camgrab list | camgrab <outdir> [count] [every_ms] [name]")
    exit(2)
}
if args[1] == "list" {
    for d in cameras() { print("\(d.localizedName)  [\(d.uniqueID)]") }
    exit(0)
}
let outDir = args[1]
let count = args.count > 2 ? Int(args[2]) ?? 5 : 5
let everyMs = args.count > 3 ? Int(args[3]) ?? 500 : 500
let wantArg: String? = args.count > 4 ? args[4] : nil

let sem = DispatchSemaphore(value: 0)
AVCaptureDevice.requestAccess(for: .video) { ok in
    if !ok { print("camgrab: camera access denied (System Settings > Privacy & Security > Camera)"); exit(3) }
    sem.signal()
}
sem.wait()

let wants = wantArg.map { [$0] } ?? ["Iriun", "Camo"]
guard let dev = wants.lazy.compactMap({ w in cameras().first(where: { $0.localizedName.localizedCaseInsensitiveContains(w) }) }).first else {
    print("camgrab: no camera named like \(wants); have: \(cameras().map { $0.localizedName })")
    exit(4)
}
try? FileManager.default.createDirectory(atPath: outDir, withIntermediateDirectories: true)

final class Grabber: NSObject, AVCaptureVideoDataOutputSampleBufferDelegate {
    let ctx = CIContext()
    var last = Date.distantPast
    var saved = 0
    let count: Int, every: TimeInterval, dir: String
    let done = DispatchSemaphore(value: 0)
    init(count: Int, every: TimeInterval, dir: String) { self.count = count; self.every = every; self.dir = dir }
    func captureOutput(_ output: AVCaptureOutput, didOutput sb: CMSampleBuffer, from conn: AVCaptureConnection) {
        guard saved < count, Date().timeIntervalSince(last) >= every, let px = CMSampleBufferGetImageBuffer(sb) else { return }
        last = Date()
        let img = CIImage(cvPixelBuffer: px)
        guard let cg = ctx.createCGImage(img, from: img.extent) else { return }
        let rep = NSBitmapImageRep(cgImage: cg)
        let f = DateFormatter(); f.dateFormat = "HHmmss-SSS"
        let path = "\(dir)/cam-\(f.string(from: Date())).jpg"   /* JPEG: a 1080p burst stays small */
        try? rep.representation(using: .jpeg, properties: [.compressionFactor: 0.85])?.write(to: URL(fileURLWithPath: path))
        saved += 1
        print("camgrab: \(path) (\(cg.width)x\(cg.height))")
        if saved >= count { done.signal() }
    }
}

let session = AVCaptureSession()
guard let input = try? AVCaptureDeviceInput(device: dev), session.canAddInput(input) else {
    print("camgrab: cannot open \(dev.localizedName)"); exit(5)
}
session.addInput(input)
let out = AVCaptureVideoDataOutput()
out.videoSettings = [kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_32BGRA]
let g = Grabber(count: count, every: Double(everyMs) / 1000.0, dir: outDir)
out.setSampleBufferDelegate(g, queue: DispatchQueue(label: "camgrab"))
session.addOutput(out)
print("camgrab: \(dev.localizedName): \(count) frame(s), one every \(everyMs) ms -> \(outDir)")
session.startRunning()
if g.done.wait(timeout: .now() + .seconds(10 + count * max(everyMs, 1) / 1000 * 2)) == .timedOut {
    print("camgrab: timed out after \(g.saved) frame(s) (is the camera streaming?)")
}
session.stopRunning()
