import SwiftUI
import UniformTypeIdentifiers
import WinCarryCore

enum Palette {
    static let background = Color(red: 0.055, green: 0.065, blue: 0.08)
    static let panel = Color(red: 0.095, green: 0.108, blue: 0.125)
    static let accent = Color(red: 0.78, green: 0.96, blue: 0.38)
    static let muted = Color(red: 0.55, green: 0.59, blue: 0.63)
}

private enum LauncherTab: String, CaseIterable {
    case library = "Library", sessions = "Sessions", files = "Files", system = "System"
    var symbol: String {
        switch self { case .library: "square.grid.2x2"; case .sessions: "display"; case .files: "folder"; case .system: "slider.horizontal.3" }
    }
}

struct LauncherView: View {
    @Bindable var model: LauncherModel
    @State private var tab: LauncherTab = .library
    @State private var showImporter = false
    @State private var query = ""
    @State private var showCredits = false

    var body: some View {
        GeometryReader { geometry in
            let wide = geometry.size.width > 700
            VStack(spacing: 0) {
                header
                if wide {
                    HStack(alignment: .top, spacing: 0) {
                        navigation(vertical: true).frame(width: 152).padding(.top, 20)
                        content(wide: true)
                    }
                } else {
                    content(wide: false)
                    navigation(vertical: false)
                }
            }
            .background(Palette.background)
        }
        .fileImporter(isPresented: $showImporter, allowedContentTypes: [.folder]) { result in
            switch result {
            case .success(let folder): model.inspectFolder(folder)
            case .failure(let error): model.alert = error.localizedDescription
            }
        }
        .sheet(isPresented: Binding(get: { !model.candidates.isEmpty }, set: { if !$0 && !model.importing { model.clearImport() } })) {
            importSheet.interactiveDismissDisabled(model.importing)
        }
        .sheet(isPresented: $showCredits) { credits }
        .sheet(isPresented: $model.interactiveSheetVisible, onDismiss: { model.cancelInteractiveProbe() }) { InteractiveDiagnosticSheet(model: model) }
        .alert("Session unavailable", isPresented: Binding(get: { model.alert != nil }, set: { if !$0 { model.alert = nil } })) {
            Button("OK") { model.alert = nil }
        } message: { Text(model.alert ?? "") }
        .onChange(of: model.snapshot.preferences) { _, _ in model.save() }
    }

    private var header: some View {
        HStack(spacing: 10) {
            Image(systemName: "cube.transparent.fill").font(.title2).foregroundStyle(Palette.accent)
            Text("WINCARRY").font(.system(size: 16, weight: .black, design: .rounded)).tracking(2)
            Spacer()
            HStack(spacing: 6) {
                Circle().fill(Palette.accent).frame(width: 5, height: 5)
                Text("LOCAL / 01").font(.system(size: 10, weight: .semibold, design: .monospaced)).tracking(1)
            }.foregroundStyle(Palette.muted)
        }
        .padding(.horizontal, 24).padding(.vertical, 18)
        .overlay(alignment: .bottom) { Rectangle().fill(.white.opacity(0.07)).frame(height: 1) }
    }

    @ViewBuilder private func navigation(vertical: Bool) -> some View {
        let items = ForEach(LauncherTab.allCases, id: \.self) { item in
            Button { tab = item } label: {
                Group {
                    if vertical {
                        HStack(spacing: 10) {
                            Image(systemName: item.symbol)
                            Text(item.rawValue).font(.system(size: 13, weight: .semibold)).lineLimit(1)
                            Spacer(minLength: 0)
                        }
                    } else {
                        VStack(spacing: 5) {
                            Image(systemName: item.symbol).font(.system(size: 17))
                            Text(item.rawValue).font(.system(size: 10, weight: .semibold)).lineLimit(1)
                        }
                    }
                }
                .foregroundStyle(tab == item ? Palette.accent : Palette.muted)
                .padding(.horizontal, 14).padding(.vertical, 14)
                .frame(maxWidth: .infinity)
                .background(tab == item ? Palette.accent.opacity(0.08) : .clear, in: RoundedRectangle(cornerRadius: 10))
            }.buttonStyle(.plain).accessibilityIdentifier("tab-\(item.rawValue.lowercased())")
        }
        if vertical { VStack(spacing: 4) { items; Spacer() }.padding(.horizontal, 12) }
        else {
            HStack(spacing: 4) { items }.padding(.horizontal, 12).padding(.vertical, 8)
                .background(Palette.background)
                .overlay(alignment: .top) { Rectangle().fill(.white.opacity(0.07)).frame(height: 1) }
        }
    }

    private func content(wide: Bool) -> some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 24) {
                switch tab {
                case .library: library(wide: wide)
                case .sessions: sessions
                case .files: DriveBrowserView(model: model)
                case .system: system
                }
            }.padding(wide ? 28 : 24).frame(maxWidth: 1100, alignment: .leading).frame(maxWidth: .infinity)
        }.scrollIndicators(.hidden)
    }

    private func title(_ overline: String, _ title: String, subtitle: String) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            Text(overline).font(.system(size: 10, weight: .bold, design: .monospaced)).tracking(2.5).foregroundStyle(Palette.accent)
            Text(title).font(.system(size: 34, weight: .bold, design: .rounded)).tracking(-1)
            Text(subtitle).font(.system(size: 13)).foregroundStyle(Palette.muted).fixedSize(horizontal: false, vertical: true)
        }
    }

    private func library(wide: Bool) -> some View {
        VStack(alignment: .leading, spacing: 22) {
            title("YOUR GAMES. YOUR DEVICE.", "Make room for play.", subtitle: "A home for your PC games, right here on iPhone.")
            featuredGame
            runtimeNotice
            if !model.snapshot.shortcuts.isEmpty {
                Text("Your shortcuts").font(.system(size: 19, weight: .bold))
                ForEach(model.snapshot.shortcuts) { shortcut in
                    Button { model.launch(shortcut) } label: {
                        HStack(spacing: 12) {
                            Image(systemName: "arrow.up.forward.app").foregroundStyle(Palette.accent)
                            VStack(alignment: .leading, spacing: 5) {
                                Text(shortcut.title).font(.system(size: 15, weight: .semibold)).foregroundStyle(.white)
                                Text("C:\\" + shortcut.executablePath.replacingOccurrences(of: "/", with: "\\"))
                                    .font(.system(size: 10, design: .monospaced)).foregroundStyle(Palette.muted).lineLimit(2)
                            }
                            Spacer(); Image(systemName: "play.fill").foregroundStyle(Palette.accent)
                        }.padding(16).background(Palette.panel, in: RoundedRectangle(cornerRadius: 14))
                    }.buttonStyle(.plain).accessibilityIdentifier("shortcut-\(shortcut.title)")
                }
            }
            HStack {
                Text("Your library").font(.system(size: 19, weight: .bold))
                Text(String(model.snapshot.games.count)).font(.system(size: 11, design: .monospaced)).foregroundStyle(Palette.muted)
                Spacer()
                Button { showImporter = true } label: { Label("Import", systemImage: "plus") }
                    .font(.system(size: 13, weight: .semibold)).accessibilityIdentifier("import-game")
            }
            if model.snapshot.games.isEmpty {
                VStack(spacing: 12) {
                    Image(systemName: "shippingbox").font(.system(size: 28, weight: .light)).foregroundStyle(Palette.muted)
                    Text("Your next session starts here.").font(.system(size: 15, weight: .semibold))
                    Text("Import a Windows game folder from Files.\nKeep the executable and its supporting files together.")
                        .font(.system(size: 12)).foregroundStyle(Palette.muted).multilineTextAlignment(.center)
                    Button("Choose a game folder") { showImporter = true }.font(.system(size: 13, weight: .semibold)).padding(.top, 4)
                }.frame(maxWidth: .infinity).padding(.vertical, 32).background(Palette.panel, in: RoundedRectangle(cornerRadius: 18))
            } else {
                TextField("Search your games", text: $query).textFieldStyle(.roundedBorder)
                ForEach(model.snapshot.games.filter { query.isEmpty || $0.title.localizedCaseInsensitiveContains(query) }) { game in
                    Button { model.launch(game) } label: {
                        HStack(spacing: 14) {
                            Image(systemName: "gamecontroller").font(.title2).foregroundStyle(Palette.accent)
                            VStack(alignment: .leading, spacing: 5) {
                                Text(game.title).font(.system(size: 15, weight: .semibold)).foregroundStyle(.white)
                                Text("Imported · \(game.architecture.rawValue) · Runtime required").font(.system(size: 11)).foregroundStyle(Palette.muted)
                            }
                            Spacer(); Image(systemName: "arrow.up.right").foregroundStyle(Palette.muted)
                        }.padding(18).background(Palette.panel, in: RoundedRectangle(cornerRadius: 14))
                    }.buttonStyle(.plain)
                }
            }
            Button { tab = .sessions } label: {
                HStack { Text("Looking for Steam or the desktop?"); Spacer(); Image(systemName: "arrow.right") }
                    .font(.system(size: 12)).foregroundStyle(Palette.muted)
            }.buttonStyle(.plain)
        }
    }

    private var featuredGame: some View {
        ZStack(alignment: .leading) {
            RoundedRectangle(cornerRadius: 22).fill(LinearGradient(colors: [Color(red: 0.19, green: 0.14, blue: 0.28), Color(red: 0.10, green: 0.09, blue: 0.16)], startPoint: .topTrailing, endPoint: .bottomLeading))
            GeometryReader { geometry in
                ZStack {
                    ForEach(0..<4) { index in
                        RoundedRectangle(cornerRadius: 28)
                            .stroke(Color(red: 0.65, green: 0.47, blue: 0.85).opacity(0.13), lineWidth: 1)
                            .frame(width: 150 + CGFloat(index) * 42, height: 150 + CGFloat(index) * 42)
                            .rotationEffect(.degrees(35)).position(x: geometry.size.width * 0.88, y: 105)
                    }
                }.clipped()
            }.accessibilityHidden(true)
            VStack(alignment: .leading, spacing: 14) {
                Text("FIRST FLIGHT / TEST TITLE").font(.system(size: 9, weight: .bold, design: .monospaced)).tracking(2).foregroundStyle(Color(red: 0.77, green: 0.65, blue: 0.91))
                Text("DRUNKEN GODDESS\nREFLUX").font(.system(size: 26, weight: .black, design: .rounded)).tracking(-0.6)
                Text("Steam · 4150720").font(.system(size: 11, design: .monospaced)).foregroundStyle(.white.opacity(0.5))
                HStack(spacing: 8) {
                    Text("NOT INSTALLED").font(.system(size: 9, weight: .bold, design: .monospaced)).tracking(1)
                    Spacer()
                    Button { model.alert = LaunchBlocker.runtimeMissing.localizedDescription } label: {
                        HStack(spacing: 8) { Text("Setup requirements"); Image(systemName: "arrow.up.right") }
                            .font(.system(size: 11, weight: .semibold)).padding(.horizontal, 12).padding(.vertical, 10)
                            .background(.white.opacity(0.09), in: Capsule())
                    }.buttonStyle(.plain).accessibilityIdentifier("test-game-requirements")
                }.foregroundStyle(.white.opacity(0.75))
            }.padding(22)
        }.fixedSize(horizontal: false, vertical: true)
    }

    private var runtimeNotice: some View {
        HStack(alignment: .top, spacing: 12) {
            Image(systemName: "wrench.and.screwdriver").foregroundStyle(Palette.accent)
            VStack(alignment: .leading, spacing: 5) {
                Text("The launcher is ready for its engine.").font(.system(size: 12, weight: .semibold))
                Text("Wine + FEX integration is in development. Steam and games cannot run in this build yet.")
                    .font(.system(size: 12)).foregroundStyle(Palette.muted).fixedSize(horizontal: false, vertical: true)
            }
        }.padding(16).frame(maxWidth: .infinity, alignment: .leading)
            .background(Palette.accent.opacity(0.035), in: RoundedRectangle(cornerRadius: 14))
            .overlay { RoundedRectangle(cornerRadius: 14).stroke(Palette.accent.opacity(0.12), lineWidth: 1) }
    }

    private var sessions: some View {
        VStack(alignment: .leading, spacing: 22) {
            title("CHOOSE YOUR SPACE", "Two ways in.", subtitle: "One local Windows environment for Steam and your other launchers.")
            sessionCard(.bigPicture, symbol: "gamecontroller", detail: "Steam’s controller-friendly interface. Browse, install, and play once the runtime is integrated.")
            sessionCard(.desktop, symbol: "desktopcomputer", detail: "Your fallback workspace for installers, supporting tools, and extra Windows launchers.")
            runtimeNotice
        }
    }

    private func sessionCard(_ mode: SessionMode, symbol: String, detail: String) -> some View {
        Button { model.launch(.session(mode)) } label: {
            VStack(alignment: .leading, spacing: 14) {
                HStack { Image(systemName: symbol).font(.system(size: 30, weight: .light)).foregroundStyle(Palette.accent); Spacer(); Image(systemName: "arrow.up.right").foregroundStyle(Palette.muted) }
                Text(mode.title).font(.system(size: 22, weight: .bold)).foregroundStyle(.white)
                Text(detail).font(.system(size: 13)).foregroundStyle(Palette.muted).multilineTextAlignment(.leading)
                Text("RUNTIME REQUIRED").font(.system(size: 9, weight: .semibold, design: .monospaced)).tracking(1.5).foregroundStyle(Palette.accent)
            }.frame(maxWidth: .infinity, alignment: .leading).padding(22).background(Palette.panel, in: RoundedRectangle(cornerRadius: 18))
        }.buttonStyle(.plain).accessibilityIdentifier("session-\(mode.rawValue)")
    }

    private var system: some View {
        VStack(alignment: .leading, spacing: 22) {
            title("UNDER THE HOOD", "Your setup.", subtitle: "Launch preferences, runtime status, and the people behind the tools.")
            VStack(alignment: .leading, spacing: 18) {
                Text("LAUNCH PREFERENCES").font(.system(size: 10, weight: .bold, design: .monospaced)).tracking(1.5).foregroundStyle(Palette.muted)
                Toggle("Automatically request JIT", isOn: $model.snapshot.preferences.automaticallyRequestJIT)
                    .font(.system(size: 14, weight: .medium)).accessibilityIdentifier("automatic-jit")
                Text("When enabled, WinCarry can request StikDebug before a supported runtime launch. When off, use Enable JIT manually. Windows execution still requires JIT.")
                    .font(.system(size: 12)).foregroundStyle(Palette.muted)
                Divider()
                HStack {
                    Text("Preferred session")
                    Spacer()
                    Picker("Preferred session", selection: $model.snapshot.preferences.preferredSession) {
                        ForEach(SessionMode.allCases, id: \.self) { Text($0.title).tag($0) }
                    }.labelsHidden()
                }.font(.system(size: 13))
                HStack {
                    Text("Render resolution")
                    Spacer()
                    Picker("Render resolution", selection: $model.snapshot.preferences.resolution) {
                        ForEach(RenderResolution.allCases, id: \.self) { Text($0.rawValue).tag($0) }
                    }.labelsHidden()
                }.font(.system(size: 13))
                Text("Session and resolution preferences take effect once the Windows runtime is available.")
                    .font(.system(size: 11)).foregroundStyle(Palette.muted)
                Button { model.enableJIT() } label: { Label(model.jit.busy ? "Waiting for StikDebug…" : "Enable JIT with StikDebug", systemImage: "arrow.up.forward.app") }
                    .font(.system(size: 13, weight: .semibold)).disabled(model.jit.busy).accessibilityIdentifier("enable-jit")
                Text(model.jit.status).font(.system(size: 11)).foregroundStyle(Palette.muted)
            }.padding(20).background(Palette.panel, in: RoundedRectangle(cornerRadius: 18))
            VStack(alignment: .leading, spacing: 16) {
                Text("RUNTIME STATUS").font(.system(size: 10, weight: .bold, design: .monospaced)).tracking(1.5).foregroundStyle(Palette.muted)
                status("Wine · Windows APIs", model.wineServerAndX64Verified ? "x64/server test passed" : "Host incomplete")
                status("FEX · x86 → ARM64", model.fexProbeStatus.hasPrefix("x64 probe returned 42") ? "Probe passed" : (model.fexLinked ? "Linked · ready to test" : "Device build only"))
                status("Graphics · DirectX → Metal", "Not integrated")
                status("JIT activation", model.jit.verified ? "Native probe passed" : "Not verified")
                status("Development signature", model.jit.developmentSigned ? "Present" : "Not present")
                status("TXM protection", model.jit.txmDescription)
                Button("Run x64 FEX diagnostic") { model.runFEXProbe() }
                    .font(.system(size: 13, weight: .semibold)).disabled(model.nativeDiagnosticBusy || !model.fexLinked)
                Text(model.fexProbeStatus).font(.system(size: 11)).foregroundStyle(Palette.muted)
                Button("Run Wine PE loader test") { model.runWineLoaderProbe() }
                    .font(.system(size: 13, weight: .semibold)).disabled(model.nativeDiagnosticBusy || !model.fexLinked)
                    .accessibilityIdentifier("wine-loader-probe")
                Text(model.wineProbeStatus).font(.system(size: 11)).foregroundStyle(Palette.muted)
                Button("Run Wine process/server + x64 test") { model.runWineProcessProbe() }
                    .font(.system(size: 13, weight: .semibold)).disabled(model.nativeDiagnosticBusy || !model.fexLinked)
                    .accessibilityIdentifier("wine-process-probe")
                Text(model.wineProcessStatus).font(.system(size: 11)).foregroundStyle(Palette.muted)
                Button("Run process/DLL startup test") { model.runStartupProbe() }
                    .font(.system(size: 13, weight: .semibold)).disabled(model.nativeDiagnosticBusy || !model.fexLinked)
                    .accessibilityIdentifier("wine-startup-probe")
                Text(model.startupProbeStatus).font(.system(size: 11)).foregroundStyle(Palette.muted)
                Button("Run Wine Win32 console test") { model.runConsoleProbe() }
                    .font(.system(size: 13, weight: .semibold)).disabled(model.nativeDiagnosticBusy || !model.fexLinked)
                    .accessibilityIdentifier("wine-console-probe")
                Text(model.consoleProbeStatus).font(.system(size: 11)).foregroundStyle(Palette.muted)
                Button("Run Wine software bitmap test") { model.runGraphicsProbe() }
                    .font(.system(size: 13, weight: .semibold)).disabled(model.nativeDiagnosticBusy || !model.fexLinked)
                    .accessibilityIdentifier("wine-graphics-probe")
                Text(model.graphicsProbeStatus).font(.system(size: 11)).foregroundStyle(Palette.muted)
                if let preview = model.graphicsPreview {
                    Image(uiImage: preview).resizable().interpolation(.none).aspectRatio(contentMode: .fit)
                        .accessibilityLabel("Guest-rendered Wine software bitmap").accessibilityIdentifier("wine-bitmap-preview")
                    Text("Memory bitmap preview · Fixed GDI surface test")
                        .font(.system(size: 11)).foregroundStyle(Palette.muted)
                }
                Button("Run Wine window/display test") { model.runWindowProbe() }
                    .font(.system(size: 13, weight: .semibold)).disabled(model.nativeDiagnosticBusy || !model.fexLinked)
                    .accessibilityIdentifier("wine-window-probe")
                Text(model.windowProbeStatus).font(.system(size: 11)).foregroundStyle(Palette.muted)
                Button("Run interactive Windows GUI + Metal test") { model.runInteractiveProbe() }
                    .font(.system(size: 13, weight: .semibold)).disabled(model.nativeDiagnosticBusy || !model.fexLinked)
                    .accessibilityIdentifier("interactive-gpu-probe")
                Text(model.interactiveStatus).font(.system(size: 11)).foregroundStyle(Palette.muted)
                Button("Run Direct3D startup check") { model.runDirect3DProbe() }
                    .font(.system(size: 13, weight: .semibold)).disabled(model.nativeDiagnosticBusy || !model.fexLinked)
                    .accessibilityIdentifier("direct3d-startup-probe")
                Text(model.direct3DStatus).font(.system(size: 11)).foregroundStyle(Palette.muted)
                Button("Run native Vulkan GPU test") { model.runVulkanProbe() }
                    .font(.system(size: 13, weight: .semibold)).disabled(model.nativeDiagnosticBusy)
                    .accessibilityIdentifier("vulkan-gpu-probe")
                Text(model.vulkanStatus).font(.system(size: 11)).foregroundStyle(Palette.muted)
                if let preview = model.vulkanPreview {
                    Image(uiImage: preview).resizable().interpolation(.none).frame(width: 96, height: 96)
                        .accessibilityLabel("Vulkan GPU clear readback").accessibilityIdentifier("vulkan-gpu-preview")
                    Text("Native Vulkan test · Windows Direct3D remains unavailable")
                        .font(.system(size: 11)).foregroundStyle(Palette.muted)
                }
                if let preview = model.windowPreview {
                    Image(uiImage: preview).resizable().interpolation(.none).aspectRatio(contentMode: .fit)
                        .accessibilityLabel("Windows window software display").accessibilityIdentifier("wine-window-preview")
                    Text("Live window frames: \(model.windowLiveFrames)").font(.system(size: 11)).foregroundStyle(Palette.muted)
                    Text("Fixed popup window test · General Windows GUI support remains incomplete")
                        .font(.system(size: 11)).foregroundStyle(Palette.muted)
                }
                Divider()
                Text("Test hardware: iPhone 13 Pro Max · A15 · 6 GB").font(.system(size: 11)).foregroundStyle(Palette.muted)
                Text("Drunken Goddess Reflux compatibility is untested.").font(.system(size: 11)).foregroundStyle(Palette.muted)
            }.padding(20).background(Palette.panel, in: RoundedRectangle(cornerRadius: 18))
            Button { showCredits = true } label: {
                HStack { Label("Credits & open source", systemImage: "heart"); Spacer(); Image(systemName: "chevron.right") }
                    .font(.system(size: 13)).foregroundStyle(Palette.muted)
            }.buttonStyle(.plain)
            Text("WINCARRY / DEVELOPMENT 0.2").font(.system(size: 9, design: .monospaced)).tracking(2).foregroundStyle(Palette.muted.opacity(0.6))
        }
    }

    private func status(_ name: String, _ value: String) -> some View {
        HStack { Text(name).font(.system(size: 12)); Spacer(); Text(value).font(.system(size: 10, design: .monospaced)).foregroundStyle(Palette.muted) }
    }

    private var importSheet: some View {
        NavigationStack {
            List {
                Section {
                    Text("Choose the game’s executable. Its entire folder will be copied into WinCarry; allow enough free storage for another copy.")
                    Text("Importing files does not verify ownership or guarantee compatibility. Steam-managed games should eventually be installed through Steam.").foregroundStyle(.secondary)
                }
                Section("Windows executables") {
                    ForEach(model.candidates) { candidate in
                        Button { model.importGame(candidate) } label: {
                            VStack(alignment: .leading, spacing: 5) {
                                Text(candidate.relativePath).foregroundStyle(.primary)
                                Text(candidate.architecture.rawValue).font(.caption).foregroundStyle(.secondary)
                            }
                        }.disabled(model.importing)
                    }
                }
                if model.importing { ProgressView("Copying game folder…") }
            }.navigationTitle("Import game")
                .toolbar { if !model.importing { ToolbarItem(placement: .cancellationAction) { Button("Cancel") { model.clearImport() } } } }
        }
    }

    private var credits: some View {
        NavigationStack {
            List {
                Section("Original launcher") { Text("WinCarry’s launcher and application code were written for this project. No other launcher is bundled or forked.") }
                Section("Runtime dependencies") {
                    Link("Wine · Wine project contributors", destination: URL(string: "https://www.winehq.org/")!)
                    Link("FEX · FEX-Emu contributors", destination: URL(string: "https://github.com/FEX-Emu/FEX")!)
                    Link("FEX iOS port · Will Faust", destination: URL(string: "https://github.com/willfaust/FEX")!)
                    Link("Wine library port · Will Faust", destination: URL(string: "https://github.com/willfaust/wine")!)
                    Link("StikDebug / StikJIT · contributors", destination: URL(string: "https://github.com/StikDebug/StikJIT")!)
                    Link("MoltenVK · Brenwill, Khronos & contributors", destination: URL(string: "https://github.com/KhronosGroup/MoltenVK")!)
                    Link("DXVK · DXVK contributors", destination: URL(string: "https://github.com/doitsujin/dxvk")!)
                    Text("MoltenVK 1.4.2 supplies the native Vulkan diagnostic. DXVK 3.2.1 DLLs are staged for integration; the Windows Vulkan bridge and Direct3D execution remain unfinished.").font(.footnote)
                    Text("Device builds link FEX and include a Wine DLL for the restricted loader test. Steam's required host services are unfinished. WinCarry's host adapters are original. The credited library ports carry GPL-3.0-or-later terms in addition to upstream notices; bundled texts are available below.").font(.footnote)
                    NavigationLink("Bundled license texts") { LicenseListView() }
                }
                Section("External software") {
                    Text("Steam and Steam Big Picture belong to Valve. StikDebug belongs to its contributors. Games and launchers remain the property of their respective owners.")
                }
            }.navigationTitle("Credits").toolbar { ToolbarItem(placement: .confirmationAction) { Button("Done") { showCredits = false } } }
        }
    }

}

private struct LicenseListView: View {
    private var files: [URL] {
        guard let directory = Bundle.main.url(forResource: "Licenses", withExtension: nil) else { return [] }
        return ((try? FileManager.default.contentsOfDirectory(at: directory, includingPropertiesForKeys: nil)) ?? [])
            .sorted { $0.lastPathComponent < $1.lastPathComponent }
    }
    var body: some View {
        List(files, id: \.lastPathComponent) { file in
            NavigationLink(file.deletingPathExtension().lastPathComponent) {
                ScrollView { Text((try? String(contentsOf: file, encoding: .utf8)) ?? "License text could not be read.")
                    .font(.system(size: 12, design: .monospaced)).frame(maxWidth: .infinity, alignment: .leading).padding() }
                    .navigationTitle(file.deletingPathExtension().lastPathComponent)
            }
        }.navigationTitle("Licenses")
    }
}
