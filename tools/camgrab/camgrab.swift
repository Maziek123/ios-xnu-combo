// camgrab: save frames from a Mac camera (default: Iriun, 1080p, else Camo, 720p when free) as JPEG files, to look at the
// phone's screen during a test round without eyes on it.
//   swiftc -O -o camgrab camgrab.swift
//   ./camgrab list                              # cameras macOS offers
//   ./camgrab <outdir> [count] [every_ms] [name] # e.g. ./camgrab logs/cam 10 500
//   ./camgrab record <out.mov> [seconds] [name]  # video only (no audio input is ever opened: no microphone), native rate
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
    print("usage: camgrab list | camgrab <outdir> [count] [every_ms] [name] | camgrab record <out.mov> [seconds] [name]")
    exit(2)
}
if args[1] == "list" {
    for d in cameras() { print("\(d.localizedName)  [\(d.uniqueID)]") }
    exit(0)
}
let recording = args[1] == "record"
let recPath = recording && args.count > 2 ? args[2] : ""
let recSeconds = recording && args.count > 3 ? Double(args[3]) ?? 10 : 10
if recording && recPath.isEmpty {
    print("usage: camgrab record <out.mov> [seconds] [name]")
    exit(2)
}
let outDir = recording ? (recPath as NSString).deletingLastPathComponent : args[1]
let count = !recording && args.count > 2 ? Int(args[2]) ?? 5 : 5
let everyMs = !recording && args.count > 3 ? Int(args[3]) ?? 500 : 500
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
session.addInput(input)   /* the camera only: no audio device input is created, so nothing records sound */

if recording {
    /* Iriun's virtual camera refuses AVCaptureMovieFileOutput ("Cannot Record"): write the frames ourselves with
     * AVAssetWriter, H.264, video track only, timed by the camera's own timestamps. */
    final class Writer: NSObject, AVCaptureVideoDataOutputSampleBufferDelegate {
        let url: URL
        var writer: AVAssetWriter?
        var input: AVAssetWriterInput?
        var frames = 0
        var stop = false
        init(url: URL) { self.url = url }
        func captureOutput(_ output: AVCaptureOutput, didOutput sb: CMSampleBuffer, from conn: AVCaptureConnection) {
            if stop { return }
            if writer == nil {
                guard let fmt = CMSampleBufferGetFormatDescription(sb) else { return }
                let dim = CMVideoFormatDescriptionGetDimensions(fmt)
                guard let w = try? AVAssetWriter(outputURL: url, fileType: .mov) else { stop = true; return }
                let inp = AVAssetWriterInput(mediaType: .video, outputSettings: [
                    AVVideoCodecKey: AVVideoCodecType.h264,
                    AVVideoWidthKey: Int(dim.width), AVVideoHeightKey: Int(dim.height)])
                inp.expectsMediaDataInRealTime = true
                w.add(inp)
                w.startWriting()
                w.startSession(atSourceTime: CMSampleBufferGetPresentationTimeStamp(sb))
                writer = w; input = inp
            }
            if let inp = input, inp.isReadyForMoreMediaData, inp.append(sb) { frames += 1 }
        }
    }
    let url = URL(fileURLWithPath: recPath)
    try? FileManager.default.removeItem(at: url)
    let out = AVCaptureVideoDataOutput()
    out.alwaysDiscardsLateVideoFrames = false
    let wr = Writer(url: url)
    let q = DispatchQueue(label: "camgrab.rec")
    out.setSampleBufferDelegate(wr, queue: q)
    guard session.canAddOutput(out) else { print("camgrab: cannot record from \(dev.localizedName)"); exit(5) }
    session.addOutput(out)
    session.startRunning()
    /* after startRunning (the session preset would reset it): 1920x1080 at the requested rate (default 30; Iriun offers 30-60); camera's native pixel format, no conversion */
    let wantFps = Double(ProcessInfo.processInfo.environment["CAMGRAB_FPS"] ?? "") ?? 30
    if let f = dev.formats.first(where: { CMVideoFormatDescriptionGetDimensions($0.formatDescription).width == 1920 &&
        CMVideoFormatDescriptionGetDimensions($0.formatDescription).height == 1080 }),
       (try? dev.lockForConfiguration()) != nil {
        dev.activeFormat = f
        if f.videoSupportedFrameRateRanges.contains(where: { $0.minFrameRate <= wantFps && wantFps <= $0.maxFrameRate }) {
            dev.activeVideoMinFrameDuration = CMTime(value: 1, timescale: CMTimeScale(wantFps))
            dev.activeVideoMaxFrameDuration = CMTime(value: 1, timescale: CMTimeScale(wantFps))
        }
        dev.unlockForConfiguration()
    }
    Thread.sleep(forTimeInterval: 0.5)
    print("camgrab: \(dev.localizedName): recording \(recSeconds) s (video only) -> \(recPath)")
    Thread.sleep(forTimeInterval: recSeconds)
    q.sync { wr.stop = true }
    session.stopRunning()
    guard let w = wr.writer, let inp = wr.input else { print("camgrab: no frames (is the camera streaming?)"); exit(6) }
    inp.markAsFinished()
    let fin = DispatchSemaphore(value: 0)
    w.finishWriting { fin.signal() }
    _ = fin.wait(timeout: .now() + 20)
    let fps = Double(wr.frames) / recSeconds
    print("camgrab: \(recPath): \(wr.frames) frames in \(recSeconds) s (~\(String(format: "%.1f", fps)) fps), video only, status \(w.status.rawValue)\(w.error.map { " (\($0.localizedDescription))" } ?? "")")
    exit(w.status == .completed ? 0 : 7)
}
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
