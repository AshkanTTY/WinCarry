import SwiftUI
import UniformTypeIdentifiers
import WinCarryCore

struct DriveBrowserView: View {
    @Bindable var model: LauncherModel
    @State private var directory = ""
    @State private var items: [DriveItem] = []
    @State private var importer = false
    @State private var importFolders = false
    @State private var createFolder = false
    @State private var folderName = ""
    @State private var shortcutItem: DriveItem?
    @State private var movingItem: DriveItem?

    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            Text("WINDOWS STORAGE").font(.system(size: 10, weight: .bold, design: .monospaced)).tracking(2).foregroundStyle(Palette.accent)
            Text("Bring your own tools.").font(.system(size: 30, weight: .bold, design: .rounded))
            Text("Import installers or complete folders into C:\\Inbox. Move them anywhere in this drive, then save a shortcut to an installed program.")
                .font(.system(size: 13)).foregroundStyle(Palette.muted)
            HStack {
                if !directory.isEmpty { Button { directory = parent(directory) } label: { Image(systemName: "arrow.up") }.accessibilityLabel("Parent folder") }
                Text("C:\\" + directory.replacingOccurrences(of: "/", with: "\\"))
                    .font(.system(size: 12, design: .monospaced)).lineLimit(2)
                Spacer()
                Menu {
                    Button("Import files…", systemImage: "doc.badge.plus") { importFolders = false; importer = true }
                    Button("Import folder…", systemImage: "folder.badge.plus") { importFolders = true; importer = true }
                    Button("New folder", systemImage: "folder") { folderName = ""; createFolder = true }
                } label: { Image(systemName: "plus.circle").font(.title2) }
                    .disabled(model.importing).accessibilityIdentifier("windows-file-actions")
            }
            if model.importing { ProgressView("Copying into Inbox…").font(.caption) }
            if items.isEmpty {
                Text("This folder is empty.").font(.system(size: 13)).foregroundStyle(Palette.muted)
                    .frame(maxWidth: .infinity).padding(.vertical, 36)
            }
            ForEach(items) { item in
                HStack(spacing: 12) {
                    Button {
                        if item.isDirectory { directory = item.relativePath }
                        else if item.isExecutable { model.runWindowsFile(item.relativePath) }
                    } label: {
                        HStack(spacing: 12) {
                            Image(systemName: item.isDirectory ? "folder.fill" : item.isExecutable ? "app.badge" : "doc")
                                .foregroundStyle(item.isDirectory ? Palette.accent : Palette.muted).frame(width: 25)
                            Text(item.name).font(.system(size: 14)).foregroundStyle(.white).multilineTextAlignment(.leading)
                            Spacer()
                            if item.isDirectory { Image(systemName: "chevron.right").foregroundStyle(Palette.muted) }
                        }.contentShape(Rectangle())
                    }.buttonStyle(.plain).accessibilityIdentifier("drive-item-\(item.name)")
                    Menu {
                        if item.isExecutable {
                            Button("Run executable", systemImage: "play") { model.runWindowsFile(item.relativePath) }
                            Button("Create launcher shortcut", systemImage: "arrow.up.forward.app") { shortcutItem = item }
                        }
                        Button("Move to folder…", systemImage: "folder") { movingItem = item }
                    } label: { Image(systemName: "ellipsis.circle").padding(.vertical, 8) }
                        .accessibilityLabel("Actions for \(item.name)")
                }.padding(16).background(Palette.panel, in: RoundedRectangle(cornerRadius: 12))
            }
            Text("Files is also available under On My iPhone › WinCarry › PCVulkan › Windows › drive_c. Imports keep the original files. Shortcuts launch directly in the same Windows environment once its runtime is available.")
                .font(.system(size: 11)).foregroundStyle(Palette.muted)
        }
        .task(id: directory + String(model.fileRevision)) { reload() }
        .fileImporter(isPresented: $importer, allowedContentTypes: importFolders ? [.folder] : [.data], allowsMultipleSelection: true) { result in
            switch result {
            case .success(let urls): model.importWindowsItems(urls)
            case .failure(let error): model.alert = error.localizedDescription
            }
        }
        .alert("New folder", isPresented: $createFolder) {
            TextField("Folder name", text: $folderName)
            Button("Cancel", role: .cancel) {}
            Button("Create") {
                do { try model.drive.createDirectory(named: folderName, in: directory); reload() }
                catch { model.alert = error.localizedDescription }
            }
        }
        .sheet(item: $shortcutItem) { item in ShortcutEditor(model: model, item: item) }
        .sheet(item: $movingItem) { item in
            MoveDestinationView(model: model, source: item.relativePath) {
                movingItem = nil; reload()
            }
        }
    }

    private func parent(_ path: String) -> String { (path as NSString).deletingLastPathComponent }
    private func reload() {
        do { items = try model.drive.list(directory) }
        catch { items = []; model.alert = error.localizedDescription }
    }
}

private struct ShortcutEditor: View {
    @Bindable var model: LauncherModel
    let item: DriveItem
    @Environment(\.dismiss) private var dismiss
    @State private var title = ""
    @State private var workingDirectory = ""
    @State private var argumentLines = ""
    @State private var error: String?

    var body: some View {
        NavigationStack {
            Form {
                Section("Launcher shortcut") {
                    TextField("Name", text: $title).accessibilityIdentifier("shortcut-name")
                    LabeledContent("Executable", value: "C:\\" + item.relativePath.replacingOccurrences(of: "/", with: "\\"))
                    TextField("Working directory, relative to C:", text: $workingDirectory)
                        .textInputAutocapitalization(.never).autocorrectionDisabled()
                }
                Section {
                    TextEditor(text: $argumentLines).frame(minHeight: 90).font(.system(.body, design: .monospaced))
                        .textInputAutocapitalization(.never).autocorrectionDisabled()
                } header: { Text("Arguments, one per line") } footer: {
                    Text("Spaces inside a line stay in one argument. No shell commands are evaluated. The shortcut starts this executable directly, without opening the desktop first.")
                }
                if let error { Section { Text(error).foregroundStyle(.red) } }
            }.navigationTitle("Create shortcut")
                .toolbar {
                    ToolbarItem(placement: .cancellationAction) { Button("Cancel") { dismiss() } }
                    ToolbarItem(placement: .confirmationAction) {
                        Button("Save") {
                            do {
                                try model.createShortcut(title: title, executablePath: item.relativePath,
                                    workingDirectory: workingDirectory,
                                    arguments: argumentLines.components(separatedBy: .newlines).filter { !$0.isEmpty })
                                dismiss()
                            } catch { self.error = error.localizedDescription }
                        }.accessibilityIdentifier("save-shortcut")
                    }
                }
                .onAppear {
                    title = (item.name as NSString).deletingPathExtension
                    workingDirectory = (item.relativePath as NSString).deletingLastPathComponent
                }
        }
    }
}

private struct MoveDestinationView: View {
    @Bindable var model: LauncherModel
    let source: String
    let completed: () -> Void
    @Environment(\.dismiss) private var dismiss
    @State private var directory = ""
    @State private var folders: [DriveItem] = []
    @State private var error: String?

    var body: some View {
        NavigationStack {
            List {
                Section {
                    Text("Move \((source as NSString).lastPathComponent) to C:\\" + directory.replacingOccurrences(of: "/", with: "\\"))
                    if let error { Text(error).foregroundStyle(.red) }
                    if !directory.isEmpty {
                        Button("Parent folder", systemImage: "arrow.up") { directory = (directory as NSString).deletingLastPathComponent }
                    }
                }
                Section("Folders") {
                    ForEach(folders) { folder in
                        Button(folder.name, systemImage: "folder") { directory = folder.relativePath }
                    }
                }
            }.navigationTitle("Move item")
                .task(id: directory) {
                    do {
                        folders = try model.drive.list(directory).filter {
                            $0.isDirectory && $0.relativePath != source && !$0.relativePath.hasPrefix(source + "/")
                        }
                    } catch { self.error = error.localizedDescription }
                }
                .toolbar {
                    ToolbarItem(placement: .cancellationAction) { Button("Cancel") { dismiss() } }
                    ToolbarItem(placement: .confirmationAction) {
                        Button("Move here") {
                            do { try model.moveWindowsItem(source, into: directory); completed() }
                            catch { self.error = error.localizedDescription }
                        }
                    }
                }
        }
    }
}
