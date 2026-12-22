// pes6ctl: helpers de macOS para tools/pes6_pilot.py (lo compila solo con swiftc).
//   pes6ctl win <pid>                    -> id de la ventana del proceso (para screencapture -l)
//   pes6ctl keys <pid> <holdMs> <code>…  -> pulsa a la vez esas teclas solo en ese proceso
import CoreGraphics
import Foundation

let a = CommandLine.arguments
func die(_ m: String) -> Never { fputs(m + "\n", stderr); exit(2) }
guard a.count >= 3, let pid = Int32(a[2]) else { die("uso: pes6ctl win <pid> | keys <pid> <holdMs> <code>...") }

switch a[1] {
case "win":
    let list = CGWindowListCopyWindowInfo([.optionAll], kCGNullWindowID) as? [[String: Any]] ?? []
    // la ventana raylib es la de mayor área del proceso
    let mine = list.filter { ($0[kCGWindowOwnerPID as String] as? Int32) == pid && ($0[kCGWindowLayer as String] as? Int) == 0 }
    func area(_ w: [String: Any]) -> Double {
        let b = w[kCGWindowBounds as String] as? [String: Double] ?? [:]
        return (b["Width"] ?? 0) * (b["Height"] ?? 0)
    }
    guard let w = mine.max(by: { area($0) < area($1) }) else { exit(1) }
    print(w[kCGWindowNumber as String]!)
case "keys":
    guard a.count >= 5, let hold = UInt32(a[3]) else { die("uso: pes6ctl keys <pid> <holdMs> <code>...") }
    let codes = a[4...].compactMap { UInt16($0) }
    let src = CGEventSource(stateID: .hidSystemState)
    for c in codes { CGEvent(keyboardEventSource: src, virtualKey: c, keyDown: true)!.postToPid(pid) }
    usleep(hold * 1000)
    for c in codes.reversed() { CGEvent(keyboardEventSource: src, virtualKey: c, keyDown: false)!.postToPid(pid) }
default:
    die("subcomando desconocido: \(a[1])")
}
