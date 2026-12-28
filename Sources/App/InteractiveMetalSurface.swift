import SwiftUI
import MetalKit

final class NativeInputSession: @unchecked Sendable {
    let handle: OpaquePointer
    init?() { guard let value = wc_input_create() else { return nil }; handle = value }
    deinit { wc_input_cancel(handle); wc_input_release(handle) }
    func cancel() { wc_input_cancel(handle) }
    @discardableResult func send(_ kind: UInt32, value: UInt32 = 0, x: Int32 = 0, y: Int32 = 0) -> Bool {
        wc_input_send(handle, WCInputEvent(kind: kind, value: value, x: x, y: y)) != 0
    }
}

@MainActor
final class InteractiveMetalSurface: MTKView, UIKeyInput, MTKViewDelegate {
    var input: NativeInputSession?
    var presented: (@MainActor @Sendable () -> Void)?
    var failed: (@MainActor @Sendable (String) -> Void)?
    private var runID: UUID?
    private var commands: MTLCommandQueue?
    private var pipeline: MTLRenderPipelineState?
    private var texture: MTLTexture?
    private var contentWidth = 320, contentHeight = 180
    private var lastPixels: Data?
    private(set) var initializationError: String?
    private weak var trackedTouch: UITouch?
    var hasText: Bool { true }
    override var canBecomeFirstResponder: Bool { input != nil }
    var keyboardType: UIKeyboardType = .asciiCapable
    var autocorrectionType: UITextAutocorrectionType = .no
    var autocapitalizationType: UITextAutocapitalizationType = .none
    var smartQuotesType: UITextSmartQuotesType = .no
    var smartDashesType: UITextSmartDashesType = .no
    var returnKeyType: UIReturnKeyType = .done

    override init(frame: CGRect, device: MTLDevice?) {
        super.init(frame: frame, device: device)
        isPaused = true; enableSetNeedsDisplay = true; framebufferOnly = true
        colorPixelFormat = .bgra8Unorm; clearColor = MTLClearColorMake(0.055, 0.065, 0.08, 1)
        delegate = self; isMultipleTouchEnabled = false
        isAccessibilityElement = true; accessibilityIdentifier = "interactive-metal-surface"
        accessibilityLabel = "Windows interactive GPU surface"; accessibilityTraits = [.image, .allowsDirectInteraction]
        guard let device else { return }
        commands = device.makeCommandQueue()
        let source = """
        #include <metal_stdlib>
        using namespace metal;
        struct Vertex { float4 position [[position]]; float2 uv; };
        vertex Vertex windowVertex(uint id [[vertex_id]]) {
            float2 p[4]={float2(-1,-1),float2(1,-1),float2(-1,1),float2(1,1)};
            float2 t[4]={float2(0,1),float2(1,1),float2(0,0),float2(1,0)};
            return {float4(p[id],0,1),t[id]};
        }
        fragment float4 windowFragment(Vertex v [[stage_in]],texture2d<float> pixels [[texture(0)]]) {
            constexpr sampler s(filter::nearest,address::clamp_to_edge);return pixels.sample(s,v.uv);
        }
        """
        do {
            let library = try device.makeLibrary(source: source, options: nil)
            let descriptor = MTLRenderPipelineDescriptor()
            descriptor.vertexFunction = library.makeFunction(name: "windowVertex")
            descriptor.fragmentFunction = library.makeFunction(name: "windowFragment")
            descriptor.colorAttachments[0].pixelFormat = colorPixelFormat
            pipeline = try device.makeRenderPipelineState(descriptor: descriptor)
        } catch { initializationError = "Metal presentation pipeline: \(error.localizedDescription)" }
    }
    required init(coder: NSCoder) { fatalError("Programmatic Metal surface") }
    override func didMoveToWindow() { super.didMoveToWindow(); setNeedsDisplay() }
    func beginRun(_ id: UUID) { if runID != id { runID = id; lastPixels = nil; texture = nil; setNeedsDisplay() } }
    func update(pixels: Data?, width: Int, height: Int) {
        guard let pixels, width > 0, height > 0, width <= 1024, height <= 1024, pixels.count == width * height * 4 else { return }
        guard lastPixels != pixels else { return }
        lastPixels = pixels; contentWidth = width; contentHeight = height
        // Each submitted frame is immutable. Earlier command buffers retain
        // their textures until completion, avoiding CPU writes during GPU reads.
        let descriptor = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: width, height: height, mipmapped: false)
        descriptor.usage = .shaderRead; descriptor.storageMode = .shared
        texture = device?.makeTexture(descriptor: descriptor)
        if texture == nil { failed?("Metal frame texture allocation failed"); return }
        pixels.withUnsafeBytes { bytes in
            if let base = bytes.baseAddress { texture?.replace(region: MTLRegionMake2D(0, 0, width, height), mipmapLevel: 0, withBytes: base, bytesPerRow: width * 4) }
        }
        setNeedsDisplay()
    }
    private func rectangle(in size: CGSize) -> CGRect {
        let scale = min(size.width / CGFloat(contentWidth), size.height / CGFloat(contentHeight))
        let width = CGFloat(contentWidth) * scale, height = CGFloat(contentHeight) * scale
        return CGRect(x: (size.width - width) / 2, y: (size.height - height) / 2, width: width, height: height)
    }
    func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) { setNeedsDisplay() }
    func draw(in view: MTKView) {
        guard let texture, let pipeline, let commands,
              let drawable = currentDrawable, let pass = currentRenderPassDescriptor, let command = commands.makeCommandBuffer(),
              let encoder = command.makeRenderCommandEncoder(descriptor: pass) else { return }
        let rect = rectangle(in: drawableSize)
        encoder.setViewport(MTLViewport(originX: rect.minX, originY: rect.minY, width: rect.width, height: rect.height, znear: 0, zfar: 1))
        encoder.setRenderPipelineState(pipeline); encoder.setFragmentTexture(texture, index: 0)
        encoder.drawPrimitives(type: .triangleStrip, vertexStart: 0, vertexCount: 4); encoder.endEncoding()
        let onPresented = presented, onFailed = failed
        #if !targetEnvironment(simulator)
        drawable.addPresentedHandler { _ in Task { @MainActor in onPresented?() } }
        #endif
        command.addCompletedHandler { buffer in
            if buffer.status == .error { Task { @MainActor in onFailed?("Metal presentation command failed") } }
        }
        command.present(drawable); command.commit()
    }
    private func pointer(_ kind: UInt32, touch: UITouch) {
        let rect = rectangle(in: bounds.size); guard rect.width > 0, rect.height > 0 else { return }
        let point = touch.location(in: self)
        if kind == 2 && !rect.contains(point) { return }
        let x = ((point.x - rect.minX) * CGFloat(contentWidth) / rect.width).rounded(.down)
        let y = ((point.y - rect.minY) * CGFloat(contentHeight) / rect.height).rounded(.down)
        input?.send(kind, x: Int32(max(-32768, min(32767, x))), y: Int32(max(-32768, min(32767, y))))
    }
    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
        guard trackedTouch == nil, let touch = touches.first else { return }; trackedTouch = touch; pointer(2, touch: touch)
    }
    override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) { if let touch = trackedTouch { pointer(1, touch: touch) } }
    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) { if let touch = trackedTouch { pointer(3, touch: touch) }; trackedTouch = nil }
    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { if let touch = trackedTouch { pointer(3, touch: touch) }; trackedTouch = nil }
    func insertText(_ text: String) { for unit in text.utf16 { input?.send(4, value: unit == 10 ? 13 : UInt32(unit)) } }
    func deleteBackward() { input?.send(4, value: 8) }
    private func navigationKey(_ press: UIPress) -> UInt32? {
        guard let key = press.key else { return nil }
        switch key.keyCode { case .keyboardLeftArrow: return 37; case .keyboardUpArrow: return 38; case .keyboardRightArrow: return 39; case .keyboardDownArrow: return 40; case .keyboardEscape: return 27; default: return nil }
    }
    override func pressesBegan(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        var remaining = presses
        for press in presses { if let key = navigationKey(press) { input?.send(5, value: key); remaining.remove(press) } }
        if !remaining.isEmpty { super.pressesBegan(remaining, with: event) }
    }
    override func pressesEnded(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        var remaining = presses
        for press in presses { if let key = navigationKey(press) { input?.send(6, value: key); remaining.remove(press) } }
        if !remaining.isEmpty { super.pressesEnded(remaining, with: event) }
    }
    override func pressesCancelled(_ presses: Set<UIPress>, with event: UIPressesEvent?) { pressesEnded(presses, with: event) }
}

struct InteractiveGPUView: UIViewRepresentable {
    let runID: UUID
    let pixels: Data?
    let width: Int, height: Int
    let input: NativeInputSession?
    let keyboard: Bool
    let presented: @MainActor @Sendable () -> Void
    let failed: @MainActor @Sendable (String) -> Void
    func makeUIView(context: Context) -> InteractiveMetalSurface {
        let view = InteractiveMetalSurface(frame: .zero, device: MTLCreateSystemDefaultDevice())
        view.presented = presented; view.failed = failed
        if let reason = view.initializationError { Task { @MainActor in failed(reason) } }
        return view
    }
    func updateUIView(_ view: InteractiveMetalSurface, context: Context) {
        view.beginRun(runID)
        view.input = input; view.presented = presented; view.failed = failed
        view.update(pixels: pixels, width: width, height: height)
        if keyboard && input != nil { if !view.isFirstResponder { view.becomeFirstResponder() } }
        else if view.isFirstResponder { view.resignFirstResponder() }
    }
}

struct InteractiveDiagnosticSheet: View {
    @Bindable var model: LauncherModel
    var body: some View {
        let runID = model.interactiveRunID
        NavigationStack {
            VStack(alignment: .leading, spacing: 16) {
                Text(model.interactiveVerified ? "Windows input and Metal test passed." : "Tap the gray control, open Keyboard, type A, then tap Done.")
                    .font(.system(size: 15, weight: .medium)).fixedSize(horizontal: false, vertical: true)
                if !model.interactiveVerified { Text("The input test waits up to 30 seconds.").font(.system(size: 12)).foregroundStyle(Palette.muted) }
                InteractiveGPUView(runID: runID, pixels: model.interactivePixels, width: model.interactiveWidth, height: model.interactiveHeight,
                    input: model.interactiveInput, keyboard: model.interactiveKeyboard,
                    presented: { model.interactiveFramePresented(runID) }, failed: { model.interactiveDisplayFailed($0, runID: runID) })
                    .aspectRatio(320.0 / 180.0, contentMode: .fit).frame(minHeight: 150, maxHeight: 280)
                Button(model.interactiveKeyboard ? "Hide keyboard" : "Keyboard") { model.interactiveKeyboard.toggle() }
                    .accessibilityIdentifier("interactive-keyboard").disabled(!model.probingInteractive || model.interactiveInput == nil)
                Text(model.interactiveStatus).font(.system(size: 13)).fixedSize(horizontal: false, vertical: true).accessibilityIdentifier("interactive-status")
                Text("Metal presented frames: \(model.interactiveMetalFrames)").font(.system(size: 12, design: .monospaced))
                    .accessibilityIdentifier("interactive-metal-frames")
                if model.interactiveVerified {
                    Text("GDI GPU commands: \(model.interactiveGPUCommands) · Input messages: \(model.interactiveInputMessages)")
                        .font(.system(size: 12, design: .monospaced)).foregroundStyle(Palette.muted)
                }
                Text("Metal GDI drawing and presentation · Direct3D and Steam remain unavailable")
                    .font(.system(size: 11)).foregroundStyle(Palette.muted).fixedSize(horizontal: false, vertical: true)
                    .accessibilityIdentifier("interactive-direct3d-status")
                Spacer(minLength: 0)
            }.padding(20).background(Palette.background).foregroundStyle(.white)
                .navigationTitle("Windows input + GPU").navigationBarTitleDisplayMode(.inline)
                .toolbar { ToolbarItem(placement: .confirmationAction) {
                    Button("Close") { model.cancelInteractiveProbe(); model.interactiveSheetVisible = false }
                } }
        }.tint(Palette.accent)
    }
}
