import AVFoundation
import Cocoa
import CoreMedia
import FlutterMacOS
import ScreenCaptureKit

@available(macOS 13.0, *)
final class SystemAudioStreamOutput: NSObject, SCStreamOutput {
  var onPcm: ((_ samples: [Float], _ sampleRate: Int, _ rms: Double) -> Void)?

  func stream(_ stream: SCStream, didOutputSampleBuffer sampleBuffer: CMSampleBuffer, of type: SCStreamOutputType) {
    guard type == .audio, sampleBuffer.isValid else { return }
    guard let fmtDesc = CMSampleBufferGetFormatDescription(sampleBuffer),
          let asbdPtr = CMAudioFormatDescriptionGetStreamBasicDescription(fmtDesc) else { return }
    let asbd = asbdPtr.pointee
    let sr = Int(asbd.mSampleRate)
    let channels = max(1, Int(asbd.mChannelsPerFrame))
    let numSamples = CMSampleBufferGetNumSamples(sampleBuffer)
    guard numSamples > 0, sr > 0 else { return }

    var blockBuffer: CMBlockBuffer?
    var audioBufferList = AudioBufferList()
    var listSize = MemoryLayout<AudioBufferList>.size
    let status = CMSampleBufferGetAudioBufferListWithRetainedBlockBuffer(
      sampleBuffer,
      bufferListSizeNeededOut: &listSize,
      bufferListOut: &audioBufferList,
      bufferListSize: listSize,
      blockBufferAllocator: nil,
      blockBufferMemoryAllocator: nil,
      flags: kCMSampleBufferFlag_AudioBufferList_Assure16ByteAlignment,
      blockBufferOut: &blockBuffer
    )
    guard status == noErr, let mData = audioBufferList.mBuffers.mData else { return }

    let totalFloats = Int(audioBufferList.mBuffers.mDataByteSize) / MemoryLayout<Float>.size
    guard totalFloats > 0 else { return }
    let floatPtr = mData.bindMemory(to: Float.self, capacity: totalFloats)

    let isNonInterleaved = (asbd.mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0
    let frameCount = isNonInterleaved ? totalFloats : (totalFloats / channels)
    guard frameCount > 0 else { return }

    var mono = [Float](repeating: 0, count: frameCount)
    var sumSq: Double = 0
    if isNonInterleaved || channels == 1 {
      for i in 0..<frameCount {
        let s = floatPtr[i]
        mono[i] = s
        sumSq += Double(s) * Double(s)
      }
    } else {
      let scale = 1.0 / Float(channels)
      for i in 0..<frameCount {
        var acc: Float = 0
        for c in 0..<channels {
          acc += floatPtr[i * channels + c]
        }
        let s = acc * scale
        mono[i] = s
        sumSq += Double(s) * Double(s)
      }
    }
    let rms = sqrt(sumSq / Double(frameCount))
    onPcm?(mono, sr, rms)
  }
}

final class MacAudioCaptureBridge: NSObject, FlutterStreamHandler {
  private let audioEngine = AVAudioEngine()
  private var eventSink: FlutterEventSink?
  private var isMicCapturing = false
  private var isSystemCapturing = false
  private var loggedFirstTap = false

  private var scStream: Any?
  private var scOutput: Any?
  private let scQueue = DispatchQueue(label: "com.lingualive.system_audio", qos: .userInteractive)
  private let mixLock = NSLock()
  private var sysMixBuffer: [Float] = []
  private var activeMode: String = "mic"

  func onListen(withArguments arguments: Any?, eventSink events: @escaping FlutterEventSink) -> FlutterError? {
    self.eventSink = events
    return nil
  }

  func onCancel(withArguments arguments: Any?) -> FlutterError? {
    self.eventSink = nil
    return nil
  }

  private func emitPcm(_ mono: [Float], sampleRate: Int, rms: Double, source: String) {
    guard let sink = self.eventSink else { return }
    let data = mono.withUnsafeBufferPointer { Data(buffer: $0) }
    let typed = FlutterStandardTypedData(float32: data)
    DispatchQueue.main.async {
      sink([
        "samples": typed,
        "sampleRate": sampleRate,
        "rms": rms,
        "source": source,
      ])
    }
  }

  func startCapture(source: String, completion: @escaping (Bool, String?) -> Void) {
    stopCapture()
    activeMode = source
    mixLock.lock()
    sysMixBuffer.removeAll(keepingCapacity: true)
    mixLock.unlock()

    let wantMic = (source == "mic" || source == "both")
    let wantSystem = (source == "system" || source == "both")

    let startSysIfNeeded: () -> Void = { [weak self] in
      guard let self = self else { return }
      if !wantSystem {
        completion(true, nil)
        return
      }
      if #available(macOS 13.0, *) {
        self.startSystemAudioCapture(completion: completion)
      } else {
        completion(false, "System audio capture requires macOS 13+")
      }
    }

    if wantMic {
      startMicCapture { ok, err in
        if !ok {
          completion(false, err)
        } else {
          // Best-effort system audio capture: if Screen Recording permission is not granted yet,
          // keep Mic running seamlessly without failing the session!
          if wantSystem {
            if #available(macOS 13.0, *) {
              self.startSystemAudioCapture { sysOk, sysErr in
                if !sysOk {
                  NSLog("[MacAudio] System audio unavailable (continuing with Mic only): %@", sysErr ?? "unknown")
                  self.activeMode = "mic"
                }
                completion(true, nil)
              }
            } else {
              self.activeMode = "mic"
              completion(true, nil)
            }
          } else {
            completion(true, nil)
          }
        }
      }
    } else {
      startSysIfNeeded()
    }
  }

  private func startMicCapture(completion: @escaping (Bool, String?) -> Void) {
    AVCaptureDevice.requestAccess(for: .audio) { [weak self] granted in
      DispatchQueue.main.async {
        guard let self = self else { return }
        guard granted else {
          completion(false, "Chưa cấp quyền Microphone trên macOS")
          return
        }
        do {
          let input = self.audioEngine.inputNode
          let hwFormat = input.outputFormat(forBus: 0)
          guard hwFormat.sampleRate > 0 && hwFormat.channelCount > 0 else {
            completion(false, "Không tìm thấy thiết bị Microphone")
            return
          }
          let sr = Int(hwFormat.sampleRate)
          self.loggedFirstTap = false
          input.removeTap(onBus: 0)
          input.installTap(onBus: 0, bufferSize: 2400, format: hwFormat) { [weak self] buffer, _ in
            guard let self = self else { return }
            let frameCount = Int(buffer.frameLength)
            guard frameCount > 0, let channelData = buffer.floatChannelData else { return }
            let channels = Int(buffer.format.channelCount)
            var mono = [Float](repeating: 0, count: frameCount)
            var sumSq: Double = 0
            if channels == 1 {
              let ptr = channelData[0]
              for i in 0..<frameCount {
                let s = ptr[i]
                mono[i] = s
                sumSq += Double(s) * Double(s)
              }
            } else {
              let scale = 1.0 / Float(channels)
              for i in 0..<frameCount {
                var acc: Float = 0
                for c in 0..<channels { acc += channelData[c][i] }
                let s = acc * scale
                mono[i] = s
                sumSq += Double(s) * Double(s)
              }
            }
            if self.activeMode == "both" {
              // Mix buffered system audio sample-by-sample into the mic stream (true 1x speed mixing!)
              self.mixLock.lock()
              let avail = min(frameCount, self.sysMixBuffer.count)
              if avail > 0 {
                sumSq = 0
                for i in 0..<frameCount {
                  let sysS = i < avail ? self.sysMixBuffer[i] : 0.0
                  let mixed = max(-1.0, min(1.0, mono[i] * 0.8 + sysS * 0.9))
                  mono[i] = mixed
                  sumSq += Double(mixed) * Double(mixed)
                }
                self.sysMixBuffer.removeFirst(avail)
              }
              self.mixLock.unlock()
            }
            let rms = sqrt(sumSq / Double(frameCount))
            if !self.loggedFirstTap {
              self.loggedFirstTap = true
              NSLog("[MacAudio] Mic capture active (mode=%@): frames=%d sr=%d rms=%.4f", self.activeMode, frameCount, sr, rms)
            }
            self.emitPcm(mono, sampleRate: sr, rms: rms, source: self.activeMode)
          }
          self.audioEngine.prepare()
          try self.audioEngine.start()
          self.isMicCapturing = true
          completion(true, nil)
        } catch {
          completion(false, error.localizedDescription)
        }
      }
    }
  }

  @available(macOS 13.0, *)
  private func startSystemAudioCapture(completion: @escaping (Bool, String?) -> Void) {
    SCShareableContent.getExcludingDesktopWindows(false, onScreenWindowsOnly: false) { [weak self] content, error in
      guard let self = self else { return }
      if let error = error {
        DispatchQueue.main.async {
          completion(false, "Cần cấp quyền Screen & System Audio Recording trong System Settings: \(error.localizedDescription)")
        }
        return
      }
      guard let display = content?.displays.first else {
        DispatchQueue.main.async {
          completion(false, "Không tìm thấy màn hình để bắt âm thanh hệ thống")
        }
        return
      }

      let filter = SCContentFilter(display: display, excludingWindows: [])
      let cfg = SCStreamConfiguration()
      cfg.capturesAudio = true
      cfg.excludesCurrentProcessAudio = true
      cfg.sampleRate = 48000
      cfg.channelCount = 1
      // Minimal video footprint since we only need system audio
      cfg.width = 2
      cfg.height = 2
      cfg.minimumFrameInterval = CMTime(value: 1, timescale: 1)

      let output = SystemAudioStreamOutput()
      output.onPcm = { [weak self] samples, sr, rms in
        guard let self = self else { return }
        if self.activeMode == "both" {
          // Queue into mixer buffer so mic tap mixes cleanly at 1.0x speed
          self.mixLock.lock()
          if self.sysMixBuffer.count > 48000 {
            self.sysMixBuffer.removeFirst(self.sysMixBuffer.count - 24000)
          }
          self.sysMixBuffer.append(contentsOf: samples)
          self.mixLock.unlock()
        } else {
          self.emitPcm(samples, sampleRate: sr, rms: rms, source: "system")
        }
      }
      let stream = SCStream(filter: filter, configuration: cfg, delegate: nil)
      do {
        try stream.addStreamOutput(output, type: .audio, sampleHandlerQueue: self.scQueue)
        stream.startCapture { startErr in
          DispatchQueue.main.async {
            if let startErr = startErr {
              completion(false, "Lỗi bắt âm thanh hệ thống: \(startErr.localizedDescription)")
            } else {
              self.scStream = stream
              self.scOutput = output
              self.isSystemCapturing = true
              NSLog("[MacAudio] ScreenCaptureKit System Audio capture active (48 kHz mono)")
              completion(true, nil)
            }
          }
        }
      } catch {
        DispatchQueue.main.async {
          completion(false, error.localizedDescription)
        }
      }
    }
  }

  func stopCapture() {
    if isMicCapturing {
      audioEngine.inputNode.removeTap(onBus: 0)
      audioEngine.stop()
      isMicCapturing = false
    }
    if #available(macOS 13.0, *), isSystemCapturing, let stream = scStream as? SCStream {
      stream.stopCapture { _ in }
      scStream = nil
      scOutput = nil
      isSystemCapturing = false
    }
  }
}

class MainFlutterWindow: NSWindow {
  private let audioBridge = MacAudioCaptureBridge()

  override func awakeFromNib() {
    let flutterViewController = FlutterViewController()
    let windowFrame = self.frame
    self.contentViewController = flutterViewController
    self.setFrame(windowFrame, display: true)

    RegisterGeneratedPlugins(registry: flutterViewController)

    let messenger = flutterViewController.engine.binaryMessenger
    let methodChannel = FlutterMethodChannel(name: "com.lingualive/audio", binaryMessenger: messenger)
    methodChannel.setMethodCallHandler { [weak self] call, result in
      guard let self = self else { return }
      switch call.method {
      case "startCapture":
        let args = call.arguments as? [String: Any]
        let source = (args?["source"] as? String) ?? "mic"
        self.audioBridge.startCapture(source: source) { ok, err in
          if ok {
            result(true)
          } else {
            result(FlutterError(code: "AUDIO_ERROR", message: err ?? "Unknown error", details: nil))
          }
        }
      case "stopCapture":
        self.audioBridge.stopCapture()
        result(true)
      default:
        result(FlutterMethodNotImplemented)
      }
    }

    let eventChannel = FlutterEventChannel(name: "com.lingualive/audio_pcm", binaryMessenger: messenger)
    eventChannel.setStreamHandler(audioBridge)

    super.awakeFromNib()
  }
}
