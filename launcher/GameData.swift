// The user's own copy of the game: finds the CD image in what they chose (the image, an eXoDOS zip, a folder with the game installed)
// and copies it to ~/Library/Application Support/Wipeout as the engine wants it: extracted/ (the disc's files) and CD/WipeO.bin + .cue.
import CryptoKit
import Foundation

struct ImportError: LocalizedError {
    let text: String
    init(_ text: String) { self.text = text }
    var errorDescription: String? { text }
}

/// A cue sheet and its files, read as one disc of 2352-byte sectors.
struct DiscImage {
    struct Part { let url: URL; let start: Int, sectors: Int }
    struct Track { let number: Int, audio: Bool, start: Int }
    static let sector = 2352
    let parts: [Part], tracks: [Track]
    var hasMusic: Bool { tracks.count > 1 && tracks.contains { $0.audio } }

    init(cue: URL) throws {
        guard let data = try? Data(contentsOf: cue), data.count < 1 << 20 else { throw ImportError("“\(cue.lastPathComponent)” can’t be read.") }
        let folder = cue.deletingLastPathComponent(), name = cue.lastPathComponent
        var parts: [Part] = [], tracks: [Track] = [], end = 0, open: (number: Int, audio: Bool)?
        for line in String(decoding: data, as: UTF8.self).components(separatedBy: .newlines) {
            let w = line.split(whereSeparator: { $0 == " " || $0 == "\t" }).map(String.init)
            guard let key = w.first?.uppercased() else { continue }
            if key == "FILE" {
                guard w.last?.uppercased() == "BINARY" else { throw ImportError("The music of “\(name)” is in \(w.last ?? "?") files, which the launcher can’t use. It needs a .cue with .bin files.") }
                let quoted = line.split(separator: "\"", omittingEmptySubsequences: false)
                let file = quoted.count >= 3 ? String(quoted[1]) : w.dropFirst().dropLast().joined(separator: " ")
                let leaf = file.split(whereSeparator: { $0 == "/" || $0 == "\\" }).last.map(String.init) ?? file
                guard let url = Self.find(leaf, beside: cue, in: folder) else { throw ImportError("“\(leaf)” is missing: it belongs with “\(name)”.") }
                let size = (try? FileManager.default.attributesOfItem(atPath: url.resolvingSymlinksInPath().path)[.size] as? Int) ?? 0
                parts.append(Part(url: url, start: end, sectors: size / Self.sector)); end += size / Self.sector
            } else if key == "TRACK", w.count >= 3, let n = Int(w[1]), (1...99).contains(n) {
                let mode = w[2].uppercased()
                guard mode == "AUDIO" || mode.hasSuffix("/2352") else { throw ImportError("“\(name)” is a \(mode) image, which the launcher can’t use. It needs a raw one (2352 bytes a sector).") }
                open = (n, mode == "AUDIO")
            } else if key == "INDEX", w.count >= 3, Int(w[1]) == 1, let t = open, let part = parts.last {
                let m = w[2].split(separator: ":").compactMap { Int($0) }
                guard m.count == 3, m.allSatisfy({ (0..<100).contains($0) }) else { continue }
                tracks.append(Track(number: t.number, audio: t.audio, start: part.start + (m[0] * 60 + m[1]) * 75 + m[2])); open = nil
            }
        }
        guard !tracks.isEmpty, end > 16 else { throw ImportError("“\(name)” doesn’t describe a CD.") }
        guard tracks.allSatisfy({ $0.start < end }) else { throw ImportError("“\(parts[0].url.lastPathComponent)” is incomplete: it is shorter than “\(name)” says.") }
        self.parts = parts; self.tracks = tracks
    }

    /// The file a cue sheet names; it may have been renamed along with the sheet.
    private static func find(_ name: String, beside cue: URL, in folder: URL) -> URL? {
        let files = (try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil)) ?? []
        return files.first { $0.lastPathComponent.caseInsensitiveCompare(name) == .orderedSame }
            ?? files.first { ["bin", "img"].contains($0.pathExtension.lowercased()) && $0.deletingPathExtension().lastPathComponent == cue.deletingPathExtension().lastPathComponent }
    }

    // MARK: Files of the data track (ISO 9660)

    struct Entry { let path: String; let sector: Int, size: Int }

    func read(_ sector: Int, _ size: Int) throws -> Data {
        let count = (size + 2047) / 2048, bad = ImportError("“\(parts[0].url.lastPathComponent)” is damaged or incomplete.")
        guard size >= 0, sector >= 0, let part = parts.first, sector + count <= part.sectors else { throw bad }
        let h = try FileHandle(forReadingFrom: part.url); defer { try? h.close() }
        try h.seek(toOffset: UInt64(sector * Self.sector))
        guard size > 0 else { return Data() }
        guard let raw = try h.read(upToCount: count * Self.sector), raw.count == count * Self.sector else { throw bad }
        var out = Data(capacity: count * 2048)
        for i in 0..<count {
            let at = raw.startIndex + i * Self.sector, body = at + (raw[at + 15] == 2 ? 24 : 16)
            out.append(raw[body..<body + 2048])
        }
        return Data(out.prefix(size))
    }

    func files() throws -> [Entry] {
        func u32(_ d: Data, _ i: Int) -> Int { Int(d[i]) | Int(d[i + 1]) << 8 | Int(d[i + 2]) << 16 | Int(d[i + 3]) << 24 }
        let volume = try read(16, 2048)
        guard volume[1..<6].elementsEqual("CD001".utf8) else { throw ImportError("“\(parts[0].url.lastPathComponent)” isn’t a CD-ROM image.") }
        var found: [Entry] = []
        func walk(_ sector: Int, _ size: Int, _ path: String, _ depth: Int) throws {
            guard depth < 9, size < 1 << 22 else { return }
            let d = try read(sector, size); var p = 0
            while p < d.count {
                let n = Int(d[p])
                if n == 0 { p = (p / 2048 + 1) * 2048; continue }
                guard n >= 34, p + n <= d.count, 33 + Int(d[p + 32]) <= n else { return }
                let r = Data(d[p..<p + n]); p += n
                let raw = r[33..<33 + Int(r[32])]
                if raw.count == 1, raw.first! < 2 { continue }
                let name = String(decoding: raw, as: UTF8.self).split(separator: ";").first.map { $0.uppercased() } ?? ""
                guard !name.isEmpty, !name.contains("/"), !name.hasPrefix(".") else { continue }
                if r[25] & 2 != 0 { try walk(u32(r, 2), u32(r, 10), path + name + "/", depth + 1) }
                else { found.append(Entry(path: path + name, sector: u32(r, 2), size: u32(r, 10))) }
            }
        }
        try walk(u32(volume, 158), u32(volume, 166), "", 0)
        return found
    }

    // MARK: The engine's copy

    /// CD/WipeO.bin and its cue sheet. One file is cloned as it is; a file for each track becomes one.
    func write(to folder: URL) throws {
        let fm = FileManager.default, bin = folder.appendingPathComponent("WipeO.bin")
        try fm.createDirectory(at: folder, withIntermediateDirectories: true)
        if parts.count == 1 { try fm.copyItem(at: parts[0].url.resolvingSymlinksInPath(), to: bin) } else {
            fm.createFile(atPath: bin.path, contents: nil)
            let out = try FileHandle(forWritingTo: bin); defer { try? out.close() }
            for p in parts {
                let h = try FileHandle(forReadingFrom: p.url); defer { try? h.close() }
                var left = p.sectors * Self.sector
                while left > 0 {
                    let n = try autoreleasepool { () -> Int in
                        guard let d = try h.read(upToCount: min(left, 8 << 20)), !d.isEmpty else { throw ImportError("“\(p.url.lastPathComponent)” can’t be read to its end.") }
                        try out.write(contentsOf: d); return d.count
                    }
                    left -= n
                }
            }
        }
        var cue = "FILE \"WipeO.bin\" BINARY\n"
        for t in tracks { cue += String(format: "   TRACK %d %@\n   INDEX 1 %02d:%02d:%02d\n", t.number, t.audio ? "AUDIO" : "MODE1/2352", t.start / 4500, t.start / 75 % 60, t.start % 75) }
        try cue.write(to: folder.appendingPathComponent("WipeO.cue"), atomically: true, encoding: .utf8)
    }
}

enum GameData {
    /// The programs the engine was translated from (app.sh compares them with the files it builds from).
    static let programs = ["WIPEGAME.EXE": "b53eebe2b83a15e8bdbc4138919c3c53d7cf5216cf9600cd05f173126bfe565c",
                           "MOVIE.EXE": "de6520edc65a81b94c89e012f0ef6ec91c7e0edcc327fb2cbd4b954e23a47b68"]
    static let archives = ["zip", "7z", "rar"], images = ["cue", "bin", "img", "iso"]
    static let noImage = "Wipeout checks for its original CD, so it needs the CD image with its music: a .cue file and its .bin."

    static func isReady(in support: URL) -> Bool {
        ["extracted/WIPEGAME.EXE", "extracted/MOVIE.EXE", "CD/WipeO.bin", "CD/WipeO.cue"].allSatisfy { FileManager.default.fileExists(atPath: support.appendingPathComponent($0).path) }
    }

    /// What an import that was cut short left behind.
    static func clean(_ support: URL) {
        let fm = FileManager.default
        for f in (try? fm.contentsOfDirectory(at: support, includingPropertiesForKeys: nil)) ?? [] where f.lastPathComponent.hasPrefix("import-") { try? fm.removeItem(at: f) }
    }

    /// Nothing that works is replaced before the new copy is complete.
    static func add(_ chosen: URL, to support: URL) throws {
        let fm = FileManager.default, work = support.appendingPathComponent("import-" + UUID().uuidString)
        try fm.createDirectory(at: work, withIntermediateDirectories: true)
        defer { try? fm.removeItem(at: work) }
        var place = chosen
        if archives.contains(chosen.pathExtension.lowercased()) {
            place = work.appendingPathComponent("archive")
            try fm.createDirectory(at: place, withIntermediateDirectories: true)
            try unpack(chosen, to: place)
        }
        let (disc, files) = try findDisc(in: place, named: chosen.lastPathComponent)
        let extracted = work.appendingPathComponent("extracted")
        for f in files {
            let to = extracted.appendingPathComponent(f.path)
            try fm.createDirectory(at: to.deletingLastPathComponent(), withIntermediateDirectories: true)
            try autoreleasepool { try disc.read(f.sector, f.size).write(to: to) }
        }
        try disc.write(to: work.appendingPathComponent("CD"))
        for name in ["extracted", "CD"] { // links to the disc inside an older Wipeout.app, or an earlier copy
            let to = support.appendingPathComponent(name)
            if (try? fm.attributesOfItem(atPath: to.path)) != nil { try fm.removeItem(at: to) }
            try fm.moveItem(at: work.appendingPathComponent(name), to: to)
        }
    }

    /// bsdtar reads zip, 7z and rar, and refuses paths that lead out of the folder.
    private static func unpack(_ archive: URL, to folder: URL) throws {
        let p = Process(), err = Pipe()
        p.executableURL = URL(fileURLWithPath: "/usr/bin/bsdtar")
        p.arguments = ["-xf", archive.path, "-C", folder.path]
        p.environment = ["LC_ALL": "en_US.UTF-8", "PATH": "/usr/bin:/bin"]
        p.standardError = err; p.standardInput = FileHandle.nullDevice
        try p.run()
        let said = String(decoding: err.fileHandleForReading.readDataToEndOfFile(), as: UTF8.self)
        p.waitUntilExit()
        if p.terminationStatus != 0 { throw ImportError("“\(archive.lastPathComponent)” can’t be unpacked. " + (said.split(separator: "\n").last.map(String.init) ?? "")) }
    }

    private static func findDisc(in place: URL, named name: String) throws -> (DiscImage, [DiscImage.Entry]) {
        let fm = FileManager.default; var isFolder: ObjCBool = false
        guard fm.fileExists(atPath: place.path, isDirectory: &isFolder) else { throw ImportError("“\(name)” isn’t there any more.") }
        var cues: [URL] = [], other: String?, game = false
        if isFolder.boolValue {
            let all = fm.enumerator(at: place, includingPropertiesForKeys: nil, options: [.skipsHiddenFiles, .skipsPackageDescendants])
            while let f = all?.nextObject() as? URL {
                if all!.level > 6 { all!.skipDescendants(); continue }
                switch f.pathExtension.lowercased() {
                case "cue": cues.append(f)
                case "iso", "bin", "img": other = other ?? f.lastPathComponent
                default: if f.lastPathComponent.uppercased() == "WIPEGAME.EXE" { game = true }
                }
            }
        } else if place.pathExtension.lowercased() == "cue" { cues = [place] } else {
            other = place.lastPathComponent
            let near = (try? fm.contentsOfDirectory(at: place.deletingLastPathComponent(), includingPropertiesForKeys: nil)) ?? []
            cues = near.filter { $0.pathExtension.lowercased() == "cue" }.filter { ((try? String(contentsOf: $0, encoding: .isoLatin1)) ?? "").lowercased().contains(place.lastPathComponent.lowercased()) || $0.deletingPathExtension().lastPathComponent == place.deletingPathExtension().lastPathComponent }
        }
        var why: Error?
        for cue in cues.sorted(by: { $0.path < $1.path }) {
            do {
                let disc = try DiscImage(cue: cue), files = try disc.files()
                guard files.contains(where: { $0.path == "WIPEGAME.EXE" }) else { throw ImportError("“\(cue.lastPathComponent)” isn’t the Wipeout CD.") }
                for (program, sum) in programs {
                    guard let f = files.first(where: { $0.path == program }), SHA256.hash(data: try disc.read(f.sector, f.size)).map({ String(format: "%02x", $0) }).joined() == sum
                    else { throw ImportError("“\(cue.lastPathComponent)” is another version of Wipeout (\(program) differs). This app only runs the version it was built from.") }
                }
                guard disc.hasMusic else { throw ImportError("“\(cue.lastPathComponent)” has no music tracks. " + noImage) }
                return (disc, files)
            } catch { why = why ?? error }
        }
        if let why { throw why }
        if let other { throw ImportError("“\(other)” has no .cue file with it. " + noImage) }
        throw ImportError(game ? "“\(name)” has the game, but not its CD. " + noImage : "There is no Wipeout CD image in “\(name)”. " + noImage)
    }
}
