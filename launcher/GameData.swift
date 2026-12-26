// The user's own copies of the games: finds the CD image in what they chose (the image, a zip, a folder with the game installed), sees which
// game it is, and copies it to ~/Library/Application Support/Wipeout as its engine wants it. Wipeout: extracted/ (the disc's files) and
// CD/WipeO.bin + .cue. Wipeout 2097 and XL: the disc's files in 2097/ or xl/, and their music in music/.
import CryptoKit
import Foundation

struct ImportError: LocalizedError {
    let text: String
    init(_ text: String) { self.text = text }
    var errorDescription: String? { text }
}

enum Title: String, CaseIterable, Identifiable {
    case wipeout, w2097 = "2097", xl, ati      // ati: the first game as made for ATI's 3D Rage cards, shown once its disc was added
    var id: Self { self }
    var name: String { switch self { case .wipeout: return "Wipeout"; case .w2097: return "Wipeout 2097"; case .xl: return "Wipeout XL"; case .ati: return "Wipeout 3D Rage" } }
    /// Where its copy and its saves are.
    func home(in support: URL) -> URL { self == .wipeout ? support : support.appendingPathComponent(rawValue) }
    /// Without these there is no complete copy.
    var needed: [String] { self == .wipeout ? ["extracted/WIPEGAME.EXE", "extracted/MOVIE.EXE", "CD/WipeO.bin", "CD/WipeO.cue"] : self == .ati ? ["game/WIPEOUT.EXE", "game/WIPEOUT/TRACK02/TRACK.TRV", "game/WIPEOUT/COMMON/ALLSH.PRM"] : ["game/D3D.EXE", "game/TRACK01/TRACK.WAD", "game/COMMON/CNTRL.PRM"] }
}

/// A cue sheet and its files, read as one disc of 2352-byte sectors; or an .iso, which only has the files.
struct DiscImage {
    struct Part { let url: URL; let start: Int, sectors: Int }
    struct Track { let number: Int, audio: Bool, start: Int; var end = 0 }
    static let sector = 2352
    let parts: [Part], tracks: [Track], plain: Bool          // plain: 2048 bytes a sector
    var hasMusic: Bool { tracks.count > 1 && tracks.contains { $0.audio } }

    init(cue: URL) throws {
        guard let data = try? Data(contentsOf: cue), data.count < 1 << 20 else { throw ImportError("“\(cue.lastPathComponent)” can’t be read.") }
        let folder = cue.deletingLastPathComponent(), name = cue.lastPathComponent
        var parts: [Part] = [], tracks: [Track] = [], end = 0, open: (number: Int, audio: Bool)?, gaps: [Int: Int] = [:]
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
            } else if key == "INDEX", w.count >= 3, let index = Int(w[1]), index < 2, let t = open, let part = parts.last {
                let m = w[2].split(separator: ":").compactMap { Int($0) }
                guard m.count == 3, m.allSatisfy({ (0..<100).contains($0) }) else { continue }
                let at = part.start + (m[0] * 60 + m[1]) * 75 + m[2]
                if index == 0 { gaps[t.number] = at } else { tracks.append(Track(number: t.number, audio: t.audio, start: at)); open = nil }
            }
        }
        guard !tracks.isEmpty, end > 16 else { throw ImportError("“\(name)” doesn’t describe a CD.") }
        guard tracks.allSatisfy({ $0.start < end }) else { throw ImportError("“\(parts[0].url.lastPathComponent)” is incomplete: it is shorter than “\(name)” says.") }
        for i in tracks.indices { tracks[i].end = i + 1 < tracks.count ? min(gaps[tracks[i + 1].number] ?? end, tracks[i + 1].start) : end }
        self.parts = parts; self.tracks = tracks; plain = false
    }
    init(iso: URL) throws {
        let size = (try? FileManager.default.attributesOfItem(atPath: iso.resolvingSymlinksInPath().path)[.size] as? Int) ?? 0
        guard size > 16 * 2048, size % Self.sector != 0 || size % 2048 == 0 else { throw ImportError("“\(iso.lastPathComponent)” isn’t a CD-ROM image.") }
        parts = [Part(url: iso, start: 0, sectors: size / 2048)]; tracks = []; plain = true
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
        try h.seek(toOffset: UInt64(sector * (plain ? 2048 : Self.sector)))
        guard size > 0 else { return Data() }
        if plain {
            guard let raw = try h.read(upToCount: size), raw.count == size else { throw bad }
            return Data(raw)
        }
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
                else if !name.hasSuffix(".SWP") { // (2097 and XL list their music again, as files that lie in the sound tracks)
                    found.append(Entry(path: path + name, sector: u32(r, 2), size: u32(r, 10)))
                }
            }
        }
        try walk(u32(volume, 158), u32(volume, 166), "", 0)
        return found
    }

    // MARK: The engines' copies

    /// music/track02.cdda and so on: the sound alone, 44100 times a second two 16-bit numbers.
    func writeMusic(to folder: URL) throws {
        let fm = FileManager.default; try fm.createDirectory(at: folder, withIntermediateDirectories: true)
        for t in tracks where t.audio {
            let to = folder.appendingPathComponent(String(format: "track%02d.cdda", t.number)); fm.createFile(atPath: to.path, contents: nil)
            let out = try FileHandle(forWritingTo: to); defer { try? out.close() }
            for p in parts where p.start < t.end && p.start + p.sectors > t.start {
                let from = max(t.start, p.start), to = min(t.end, p.start + p.sectors), h = try FileHandle(forReadingFrom: p.url); defer { try? h.close() }
                try h.seek(toOffset: UInt64((from - p.start) * Self.sector)); try Self.copy(from: h, to: out, count: (to - from) * Self.sector, name: p.url.lastPathComponent)
            }
        }
    }
    private static func copy(from h: FileHandle, to out: FileHandle, count: Int, name: String) throws {
        var left = count
        while left > 0 {
            left -= try autoreleasepool { () -> Int in
                guard let d = try h.read(upToCount: min(left, 8 << 20)), !d.isEmpty else { throw ImportError("“\(name)” can’t be read to its end.") }
                try out.write(contentsOf: d); return d.count
            }
        }
    }

    /// CD/WipeO.bin and its cue sheet. One file is cloned as it is; a file for each track becomes one.
    func write(to folder: URL) throws {
        let fm = FileManager.default, bin = folder.appendingPathComponent("WipeO.bin")
        try fm.createDirectory(at: folder, withIntermediateDirectories: true)
        if parts.count == 1 { try fm.copyItem(at: parts[0].url.resolvingSymlinksInPath(), to: bin) } else {
            fm.createFile(atPath: bin.path, contents: nil)
            let out = try FileHandle(forWritingTo: bin); defer { try? out.close() }
            for p in parts {
                let h = try FileHandle(forReadingFrom: p.url); defer { try? h.close() }
                try Self.copy(from: h, to: out, count: p.sectors * Self.sector, name: p.url.lastPathComponent)
            }
        }
        var cue = "FILE \"WipeO.bin\" BINARY\n"
        for t in tracks { cue += String(format: "   TRACK %d %@\n   INDEX 1 %02d:%02d:%02d\n", t.number, t.audio ? "AUDIO" : "MODE1/2352", t.start / 4500, t.start / 75 % 60, t.start % 75) }
        try cue.write(to: folder.appendingPathComponent("WipeO.cue"), atomically: true, encoding: .utf8)
    }
}

enum GameData {
    /// The programs the engines were translated from (app.sh compares them with the files it builds from).
    static let programs = ["WIPEGAME.EXE": "b53eebe2b83a15e8bdbc4138919c3c53d7cf5216cf9600cd05f173126bfe565c",
                           "MOVIE.EXE": "de6520edc65a81b94c89e012f0ef6ec91c7e0edcc327fb2cbd4b954e23a47b68"]
    static let windows: [String: Title] = ["a6dd82d06e79f16b2a49ef1d83b097ba973d6414ab15c77aaec128e9ad75a8cd": .w2097, "f70b5caa39361cd73fbf4f26192f5fe38c9a1c4299bb3388f0334a2ec0b02efd": .xl,
                                           "d2cf4adafab7707df827e936913ec3e68a4ea1b52df88b0ef16ac1358caed819": .ati]     // their D3D.EXE; the ATI edition's WIPEOUT.EXE
    static let archives = ["zip", "7z", "rar"], images = ["cue", "bin", "img", "iso"]
    static let noImage = "Wipeout checks for its original CD, so it needs the CD image with its music: a .cue file and its .bin."

    static func isReady(_ title: Title, in support: URL) -> Bool {
        title.needed.allSatisfy { FileManager.default.fileExists(atPath: title.home(in: support).appendingPathComponent($0).path) }
    }
    /// Wipeout 2097 and XL also run without: an .iso or an installed game has none.
    static func hasMusic(_ title: Title, in support: URL) -> Bool {
        title == .wipeout || FileManager.default.fileExists(atPath: title.home(in: support).appendingPathComponent("game/music/track02.cdda").path)
    }

    /// What an import that was cut short left behind.
    static func clean(_ support: URL) {
        let fm = FileManager.default
        for f in (try? fm.contentsOfDirectory(at: support, includingPropertiesForKeys: nil)) ?? [] where f.lastPathComponent.hasPrefix("import-") { try? fm.removeItem(at: f) }
    }

    /// Nothing that works is replaced before the new copy is complete. Says which game it was.
    static func add(_ chosen: URL, to support: URL) throws -> Title {
        let fm = FileManager.default, work = support.appendingPathComponent("import-" + UUID().uuidString)
        try fm.createDirectory(at: work, withIntermediateDirectories: true)
        defer { try? fm.removeItem(at: work) }
        var place = chosen
        if archives.contains(chosen.pathExtension.lowercased()) {
            place = work.appendingPathComponent("archive")
            try fm.createDirectory(at: place, withIntermediateDirectories: true)
            try unpack(chosen, to: place)
        }
        let found = try find(in: place, named: chosen.lastPathComponent), home = found.title.home(in: support), first = found.title == .wipeout
        let files = work.appendingPathComponent(first ? "extracted" : "game")
        switch found.source {
        case .disc(let disc, let entries):
            for f in entries {
                let inside = found.title == .ati ? "WIPEOUT/" : ""       // the rest of that disc is its installer
                guard f.path.hasPrefix(inside) else { continue }
                let to = files.appendingPathComponent(String(f.path.dropFirst(inside.count)))
                try fm.createDirectory(at: to.deletingLastPathComponent(), withIntermediateDirectories: true)
                try autoreleasepool { try disc.read(f.sector, f.size).write(to: to) }
            }
            if first { try disc.write(to: work.appendingPathComponent("CD")) } else if disc.hasMusic { try disc.writeMusic(to: files.appendingPathComponent("music")) }
        case .folder(let folder):
            try fm.copyItem(at: folder.resolvingSymlinksInPath(), to: files)
        }
        if !first { // a copy without the music leaves the music that is there already
            let old = home.appendingPathComponent("game/music"), new = files.appendingPathComponent("music")
            if fm.fileExists(atPath: old.path), !fm.fileExists(atPath: new.path) { try fm.copyItem(at: old, to: new) }
        }
        try fm.createDirectory(at: home, withIntermediateDirectories: true)
        for name in first ? ["extracted", "CD"] : ["game"] { // links to the disc inside an older Wipeout.app, or an earlier copy
            let to = home.appendingPathComponent(name)
            if (try? fm.attributesOfItem(atPath: to.path)) != nil { try fm.removeItem(at: to) }
            try fm.moveItem(at: work.appendingPathComponent(name), to: to)
        }
        return found.title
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

    private enum Source { case disc(DiscImage, [DiscImage.Entry]), folder(URL) }
    private static func sum(_ d: Data) -> String { SHA256.hash(data: d).map { String(format: "%02x", $0) }.joined() }

    /// Which game a disc has; `name` is what the user knows it by.
    private static func identify(_ disc: DiscImage, _ files: [DiscImage.Entry], _ name: String) throws -> Title {
        func file(_ path: String) -> DiscImage.Entry? { files.first { $0.path == path } }
        if file("WIPEGAME.EXE") != nil {
            for (program, right) in programs {
                guard let f = file(program), sum(try disc.read(f.sector, f.size)) == right
                else { throw ImportError("“\(name)” is another version of Wipeout (\(program) differs). This app only runs the version it was built from.") }
            }
            guard disc.hasMusic else { throw ImportError("“\(name)” has no music tracks. " + noImage) }
            return .wipeout
        }
        if let f = file("D3D.EXE") {
            guard let title = windows[sum(try disc.read(f.sector, f.size))] else { throw ImportError("“\(name)” is another version of Wipeout 2097 or XL (D3D.EXE differs). This app only runs the versions it was built from.") }
            guard title.needed.allSatisfy({ n in file(String(n.dropFirst(5))) != nil }) else { throw ImportError("“\(name)” is damaged or incomplete.") }
            return title
        }
        if let f = file("WIPEOUT/WIPEOUT.EXE") {
            guard windows[sum(try disc.read(f.sector, f.size))] == .ati else { throw ImportError("“\(name)” is another version of Wipeout’s ATI 3D Rage edition (WIPEOUT.EXE differs). This app only runs the version it was built from.") }
            guard Title.ati.needed.allSatisfy({ n in file("WIPEOUT/" + n.dropFirst(5)) != nil }) else { throw ImportError("“\(name)” is damaged or incomplete.") }
            return .ati
        }
        if files.contains(where: { $0.path.hasPrefix("CORPORAT/") }) { throw ImportError("“\(name)” is the press CD of Wip3out: pictures, music and texts for magazines, without the game.") }
        throw ImportError("“\(name)” isn’t a CD of Wipeout, Wipeout 2097 or Wipeout XL.")
    }

    private static func find(in place: URL, named name: String) throws -> (title: Title, source: Source) {
        let fm = FileManager.default; var isFolder: ObjCBool = false
        guard fm.fileExists(atPath: place.path, isDirectory: &isFolder) else { throw ImportError("“\(name)” isn’t there any more.") }
        var cues: [URL] = [], isos: [URL] = [], installed: [URL] = [], other: String?, game = false
        if isFolder.boolValue {
            let all = fm.enumerator(at: place, includingPropertiesForKeys: nil, options: [.skipsHiddenFiles, .skipsPackageDescendants])
            while let f = all?.nextObject() as? URL {
                if all!.level > 6 { all!.skipDescendants(); continue }
                switch f.pathExtension.lowercased() {
                case "cue": cues.append(f)
                case "iso": isos.append(f)
                case "bin", "img": other = other ?? f.lastPathComponent
                default:
                    if f.lastPathComponent.uppercased() == "WIPEGAME.EXE" { game = true }
                    if ["D3D.EXE", "WIPEOUT.EXE"].contains(f.lastPathComponent.uppercased()) { installed.append(f) }
                }
            }
        } else if place.pathExtension.lowercased() == "cue" { cues = [place] } else {
            if place.pathExtension.lowercased() == "iso" { isos = [place] } else { other = place.lastPathComponent }
            let near = (try? fm.contentsOfDirectory(at: place.deletingLastPathComponent(), includingPropertiesForKeys: nil)) ?? []
            cues = near.filter { $0.pathExtension.lowercased() == "cue" }.filter { ((try? String(contentsOf: $0, encoding: .isoLatin1)) ?? "").lowercased().contains(place.lastPathComponent.lowercased()) || $0.deletingPathExtension().lastPathComponent == place.deletingPathExtension().lastPathComponent }
        }
        var why: Error?
        func sorted(_ v: [URL]) -> [URL] { v.sorted { $0.path < $1.path } }
        for (image, cue) in sorted(cues).map({ ($0, true) }) + sorted(isos).map({ ($0, false) }) {
            do {
                let disc = try cue ? DiscImage(cue: image) : DiscImage(iso: image), files = try disc.files()
                return (try identify(disc, files, image.lastPathComponent), .disc(disc, files))
            } catch { why = why ?? error }
        }
        for program in sorted(installed) {
            let folder = program.deletingLastPathComponent()
            guard let d = try? Data(contentsOf: program), let title = windows[sum(d)] else {
                if program.lastPathComponent.uppercased() == "WIPEOUT.EXE" { continue }       // some other program
                why = why ?? ImportError("“\(name)” has another version of Wipeout 2097 or XL (D3D.EXE differs). This app only runs the versions it was built from."); continue
            }
            guard title.needed.allSatisfy({ fm.fileExists(atPath: folder.appendingPathComponent(String($0.dropFirst(5))).path) }) else {
                why = why ?? ImportError("“\(name)” is a small installation of \(title.name), which reads the rest from its CD. Choose the CD image instead."); continue
            }
            return (title, .folder(folder))
        }
        if let why { throw why }
        if let other { throw ImportError("“\(other)” has no .cue file with it. A CD image is a .cue file and its .bin.") }
        throw ImportError(game ? "“\(name)” has the game, but not its CD. " + noImage : "There is no CD image of Wipeout, Wipeout 2097 or Wipeout XL in “\(name)”.")
    }
}
