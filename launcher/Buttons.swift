// Which controller button does what in a race, and the sheet that changes it. launcher-pc/buttons.h has the same rules.
import SwiftUI

enum Action: String, CaseIterable, Identifiable {
    case thrust, fire, drop, left, right, view, pause
    var id: Self { self }
    var label: String {
        switch self {
        case .thrust: return "Thrust"
        case .fire: return "Fire weapon"
        case .drop: return "Drop weapon"
        case .left: return "Left airbrake"
        case .right: return "Right airbrake"
        case .view: return "Change view"
        case .pause: return "Pause"
        }
    }
}

/// Buttons have SDL's names, which say where they are: "a" is the lowest of the four, whatever is printed on it.
struct ButtonMap: Equatable {
    let later: Bool     // 2097 and XL, which can also drop a weapon
    private(set) var buttons: [Action: [String]]
    init(later: Bool) { self.later = later; buttons = Self.standard(later) }
    static func standard(_ later: Bool) -> [Action: [String]] {
        var b: [Action: [String]] = [.thrust: ["a"], .fire: ["x"], .left: ["leftshoulder", "lefttrigger"], .right: ["rightshoulder", "righttrigger"], .view: ["y"], .pause: ["start"]]
        if later { b[.drop] = ["b"] } else { b[.fire] = ["x", "b"] }
        return b
    }
    var actions: [Action] { Action.allCases.filter { later || $0 != .drop } }
    var isStandard: Bool { buttons == Self.standard(later) }
    mutating func reset() { buttons = Self.standard(later) }

    /// The action gets this button alone. One that loses its only button gets the action's old ones.
    mutating func assign(_ button: String, to action: Action) {
        let old = buttons[action] ?? []
        buttons[action] = [button]
        for a in actions where a != action && buttons[a]?.contains(button) == true {
            buttons[a]!.removeAll { $0 == button }
            if buttons[a]!.isEmpty { buttons[a] = old }
        }
    }

    /// As the engines read it (--buttons), and as it is saved.
    var text: String { actions.map { "\($0.rawValue)=" + (buttons[$0] ?? []).joined(separator: "+") }.joined(separator: ",") }
    /// Anything but a whole map leaves the standard one.
    mutating func read(_ text: String) {
        var new: [Action: [String]] = [:], seen = Set<String>()
        for part in text.split(separator: ",") {
            let w = part.split(separator: "=", maxSplits: 1); guard w.count == 2, let a = Action(rawValue: String(w[0])), new[a] == nil else { return }
            new[a] = w[1].split(separator: "+").map(String.init)
            guard new[a]!.allSatisfy({ Self.names[$0] != nil && seen.insert($0).inserted }) else { return }
        }
        if Set(new.keys) == Set(actions) { buttons = new }
    }

    /// What is printed on the button: on Xbox and other controllers, PlayStation's, Nintendo's. The D-pad steers and is not here.
    static let names: [String: [String]] = [
        "a": ["A", "Cross", "B"], "b": ["B", "Circle", "A"], "x": ["X", "Square", "Y"], "y": ["Y", "Triangle", "X"],
        "leftshoulder": ["LB", "L1", "L"], "rightshoulder": ["RB", "R1", "R"], "lefttrigger": ["LT", "L2", "ZL"], "righttrigger": ["RT", "R2", "ZR"],
        "leftstick": ["Left stick click", "L3", "Left stick click"], "rightstick": ["Right stick click", "R3", "Right stick click"],
        "back": ["Back", "Share", "Minus"], "start": ["Start", "Options", "Plus"], "misc1": ["Share", "Mute", "Capture"], "touchpad": ["Touchpad", "Touchpad", "Touchpad"],
        "paddle1": ["Paddle 1", "Paddle 1", "Paddle 1"], "paddle2": ["Paddle 2", "Paddle 2", "Paddle 2"], "paddle3": ["Paddle 3", "Paddle 3", "Paddle 3"], "paddle4": ["Paddle 4", "Paddle 4", "Paddle 4"]]
    func label(_ action: Action, model: Int) -> String {
        let maker = model >> 16 & 0xffff, i = maker == 0x054c ? 1 : maker == 0x057e ? 2 : 0
        return (buttons[action] ?? []).compactMap { Self.names[$0]?[i] }.joined(separator: " or ")
    }
}

struct ButtonsView: View {
    @EnvironmentObject private var game: Launcher
    @Environment(\.dismiss) private var dismiss

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("Buttons in \(game.settings.title.entry)").font(.title3.weight(.semibold)).accessibilityAddTraits(.isHeader)
            Text(hint).font(.callout).foregroundStyle(.secondary).frame(maxWidth: .infinity, minHeight: 34, alignment: .topLeading).fixedSize(horizontal: false, vertical: true)
            ForEach(game.settings.map.actions) { a in
                let waits = game.remapping == a, label = game.settings.map.label(a, model: game.shownModel)
                HStack {
                    Text(a.label).accessibilityHidden(true)
                    Spacer()
                    Button { game.remap(waits ? nil : a) } label: { Text(waits ? "Press a button…" : label).lineLimit(1).frame(width: 170) }
                        .tint(waits ? Look.accent : nil).buttonStyle(.bordered).accessibilityLabel("\(a.label): \(waits ? "press a button" : label)")
                }.frame(height: 26)
            }
            HStack {
                Button("Restore Defaults") { game.remap(nil); game.settings.map.reset() }.disabled(game.settings.map.isStandard)
                Spacer()
                Button("Done") { dismiss() }.buttonStyle(.borderedProminent).keyboardShortcut(.defaultAction)
            }.padding(.top, 8)
        }
        .padding(20).frame(width: 400)
        .background(Look.background).preferredColorScheme(.dark).tint(Look.accent)
        .onExitCommand { if game.remapping != nil { game.remap(nil) } else { dismiss() } }
    }

    private var hint: String {
        let s = game.settings
        if game.controllers.isEmpty || !game.isConnected(s.controller) { return s.controller.id > 0 ? "\(s.controller.name) is off. Turn it on to change its buttons." : "Connect a controller to change its buttons." }
        return game.remapping != nil ? "Press the button on your controller, or Esc to keep the old one." : "Click an action, then press a button. You steer with the left stick or the D-pad. Menus keep their own buttons."
    }
}
