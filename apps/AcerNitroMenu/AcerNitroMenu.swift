import AppKit
import Darwin
import Foundation
import SwiftUI

// MARK: - Kext access

/// Values the app may write, per sysctl. The same sets are in install.sh (sudoers) and in the kext.
let allowed: [String: (Int32) -> Bool] = [
    "mode": { [0, 1, 4].contains($0) },
    "fan": { (0...2).contains($0) },
    "fan_cpu": { $0 == 0 || (30...100).contains($0) },
    "fan_gpu": { $0 == 0 || (30...100).contains($0) },
    "fan_timeout": { [15, 120].contains($0) },
    "battlimit": { [0, 1].contains($0) },
    "usbcharge": { [0, 10, 20, 30].contains($0) },
    "kbtimeout": { [0, 1].contains($0) },
    "autoperf": { [0, 1].contains($0) },
    "hwpboost": { [0, 1].contains($0) },
    "pscale": { [0, 1].contains($0) },
]

func readInt(_ name: String) -> Int32? {
    var v: Int32 = 0
    var size = MemoryLayout<Int32>.size
    return sysctlbyname("kern.acernitro." + name, &v, &size, nil, 0) == 0 ? v : nil
}

func readInt64(_ name: String) -> Int64? {
    var v: Int64 = 0
    var size = MemoryLayout<Int64>.size
    return sysctlbyname("kern.acernitro." + name, &v, &size, nil, 0) == 0 ? v : nil
}

func readString(_ name: String) -> String? {
    let full = "kern.acernitro." + name
    var size = 0
    guard sysctlbyname(full, nil, &size, nil, 0) == 0, size > 0 else { return nil }
    size += 4096  // the log can grow between the two calls
    var buf = [CChar](repeating: 0, count: size)
    guard sysctlbyname(full, &buf, &size, nil, 0) == 0 else { return nil }
    return String(cString: buf)
}

// MARK: - Fan curve

struct CurvePoint: Codable, Equatable {
    var temp: Int  // °C
    var duty: Int  // %
}

let defaultCurve = [CurvePoint(temp: 50, duty: 30), CurvePoint(temp: 65, duty: 45),
                    CurvePoint(temp: 75, duty: 65), CurvePoint(temp: 85, duty: 100)]

/// Linear interpolation over points sorted by temperature, rounded to 5 % and clamped to the kext's 30–100 %.
func curveDuty(_ points: [CurvePoint], at temp: Int) -> Int32 {
    let p = points.sorted { $0.temp < $1.temp }
    guard let first = p.first, let last = p.last else { return 100 }
    var duty = Double(first.duty)
    if temp >= last.temp {
        duty = Double(last.duty)
    } else if temp > first.temp {
        for (a, b) in zip(p, p.dropFirst()) where temp <= b.temp {
            let span = Double(max(b.temp - a.temp, 1))
            duty = Double(a.duty) + Double(b.duty - a.duty) * Double(temp - a.temp) / span
            break
        }
    }
    let rounded = Int((duty / 5).rounded()) * 5
    return Int32(min(max(rounded, 30), 100))
}

enum FanChoice: Int, CaseIterable {
    case auto = 0, max = 1, fixed = 2, curve = 3
    var label: String {
        switch self {
        case .auto: return "Automático"
        case .max: return "Máximo"
        case .fixed: return "Fixo"
        case .curve: return "Curva"
        }
    }
}

enum Tab: String, CaseIterable {
    case panel = "Painel", fans = "Ventoinhas", energy = "Energia", log = "Registro"
}

// MARK: - Model

@MainActor
final class Model: ObservableObject {
    // Readings
    @Published var loaded = false
    @Published var cpuTemp: Int32 = 0
    @Published var gpuTemp: Int32 = 0
    @Published var fan0: Int32 = 0
    @Published var fan1: Int32 = 0
    @Published var ac: Int32 = 0
    @Published var pkgMw: Int32?
    @Published var pl1: Int32?
    @Published var mode: Int32 = -1
    @Published var kextFan: Int32 = 0
    @Published var battLimit: Int32 = -1
    @Published var usbCharge: Int32 = -1
    @Published var kbTimeout: Int32 = -1
    @Published var autoperf: Int32 = -1
    @Published var hwpboost: Int32 = -1
    @Published var pscale: Int32 = -1
    @Published var hwpCount: Int64 = 0
    @Published var log = ""
    @Published var message: String?

    // App-side fan control
    @Published var fanChoice: FanChoice
    @Published var fixedCPU: Double
    @Published var fixedGPU: Double
    @Published var curve: [CurvePoint]
    @Published var failsafe = false
    @Published var curveDutyNow: Int32 = 0
    @Published var tab: Tab = .panel

    static let failsafeOn: Int32 = 95, failsafeOff: Int32 = 85
    private var timer: Timer?
    private var tickCount = 0
    private var lastKeepAlive = Date.distantPast
    var dragging = false
    var windowOpen = false

    init() {
        let d = UserDefaults.standard
        fanChoice = FanChoice(rawValue: d.integer(forKey: "fanChoice")) ?? .auto
        fixedCPU = d.object(forKey: "fixedCPU") as? Double ?? 50
        fixedGPU = d.object(forKey: "fixedGPU") as? Double ?? 50
        if let data = d.data(forKey: "curve"), let c = try? JSONDecoder().decode([CurvePoint].self, from: data), c.count >= 2 {
            curve = c
        } else {
            curve = defaultCurve
        }
        refresh()
        if loaded {
            // Manual fans go back to auto 15 s after the app stops sending (crash included). Quit restores 120 s.
            write("fan_timeout", 15, force: true)
            applyFanChoice()
        }
        timer = Timer.scheduledTimer(withTimeInterval: 2, repeats: true) { [weak self] _ in
            Task { @MainActor in self?.tick() }
        }
        NotificationCenter.default.addObserver(forName: NSApplication.willTerminateNotification, object: nil, queue: .main) { [weak self] _ in
            MainActor.assumeIsolated { self?.shutdown() }
        }
    }

    func save() {
        let d = UserDefaults.standard
        d.set(fanChoice.rawValue, forKey: "fanChoice")
        d.set(fixedCPU, forKey: "fixedCPU")
        d.set(fixedGPU, forKey: "fixedGPU")
        d.set(try? JSONEncoder().encode(curve), forKey: "curve")
    }

    func tick() {
        refresh()
        guard loaded else { return }
        tickCount += 1
        let hottest = max(cpuTemp, gpuTemp)
        if hottest >= Self.failsafeOn { failsafe = true }
        if failsafe && hottest <= Self.failsafeOff {
            failsafe = false
            message = nil
            applyFanChoice()
        } else if failsafe && write("fan", 1) {  // every tick: retries a failed write, skips when already 1
            message = "Proteção: \(hottest) °C, ventoinhas no máximo até \(Self.failsafeOff) °C."
        }
        if !failsafe && fanChoice == .curve { applyCurve() }
        // Keep-alive for max and manual modes: any fan write resets the kext's watchdog (15 s while the app runs),
        // which now covers max too. A hung app lets the fans fall back to auto.
        if Date().timeIntervalSince(lastKeepAlive) >= 5 {
            if failsafe || fanChoice == .max {
                write("fan", 1, force: true)  // also re-applies max if the kext had reverted it
            } else if fanChoice == .fixed || fanChoice == .curve {
                let v = fanChoice == .curve ? curveDutyNow : Int32(fixedCPU)
                if v >= 30 { write("fan_cpu", v, force: true) }
            }
            lastKeepAlive = Date()
        }
    }

    func refresh() {
        guard let r0 = readInt("fan0_rpm") else { loaded = false; return }
        loaded = true
        fan0 = r0
        fan1 = readInt("fan1_rpm") ?? 0
        cpuTemp = readInt("cpu_temp") ?? 0
        gpuTemp = readInt("gpu_temp") ?? 0
        ac = readInt("ac") ?? 0
        kextFan = readInt("fan") ?? 0
        mode = readInt("mode") ?? -1
        autoperf = readInt("autoperf") ?? -1
        hwpboost = readInt("hwpboost") ?? -1
        pscale = readInt("pscale") ?? -1
        hwpCount = readInt64("hwpboost_count") ?? 0
        pl1 = readInt("pl1_msr")
        if let mw = readInt("pkg_mw"), mw >= 0 { pkgMw = mw }
        // These ask the firmware: only with the window open, and every 5th tick.
        if windowOpen && (tickCount % 5 == 0 || battLimit < 0) {
            battLimit = readInt("battlimit") ?? -1
            usbCharge = readInt("usbcharge") ?? -1
            kbTimeout = readInt("kbtimeout") ?? -1
        }
        if windowOpen && tab == .log { log = readString("log") ?? "" }
    }

    /// Reads first and skips the write when the kext already has the value (unless force), then reads back.
    @discardableResult
    func write(_ name: String, _ value: Int32, force: Bool = false) -> Bool {
        guard let ok = allowed[name], ok(value) else {
            message = "Valor fora da lista para \(name): \(value)"
            return false
        }
        if !force, readInt(name) == value { return true }
        let p = Process()
        let err = Pipe()
        p.executableURL = URL(fileURLWithPath: "/usr/bin/sudo")
        p.arguments = ["-n", "/usr/sbin/sysctl", "-w", "kern.acernitro.\(name)=\(value)"]
        p.standardError = err
        p.standardOutput = FileHandle.nullDevice
        do {
            try p.run()
            let data = err.fileHandleForReading.readDataToEndOfFile()
            p.waitUntilExit()
            guard p.terminationStatus == 0 else {
                let msg = String(data: data, encoding: .utf8)?.trimmingCharacters(in: .whitespacesAndNewlines) ?? ""
                message = "\(name)=\(value) recusado: \(msg). Rode install.sh para liberar o sudo."
                return false
            }
        } catch {
            message = "Não foi possível executar o sudo: \(error.localizedDescription)"
            return false
        }
        if let after = readInt(name), after != value {
            message = "Pedido \(name)=\(value), o kext informa \(after)."
            return false
        }
        return true
    }

    func applyFanChoice() {
        save()
        guard loaded, !failsafe else { return }
        switch fanChoice {
        case .auto: write("fan", 0)
        case .max: write("fan", 1)
        case .fixed:
            write("fan_cpu", Int32(fixedCPU))
            write("fan_gpu", Int32(fixedGPU))
            write("fan", 2)
        case .curve:
            curveDutyNow = 0
            applyCurve()
        }
        lastKeepAlive = Date()
    }

    func applyCurve() {
        let duty = curveDuty(curve, at: Int(cpuTemp))
        guard duty != curveDutyNow || kextFan != 2 else { return }
        write("fan_cpu", duty)
        write("fan_gpu", duty)
        write("fan", 2)
        curveDutyNow = duty
    }

    func shutdown() {
        guard loaded else { return }
        write("fan", 0)  // every mode, maximum included; skipped when already 0
        write("fan_timeout", 120, force: true)
    }

    // MARK: Descriptions of the real state

    var performanceStatus: String {
        guard loaded else { return "Kext não carregado" }
        if ac != 1 { return autoperf == 1 ? "Na bateria, automação pausada" : "Na bateria" }
        if autoperf == 0 { return "Na tomada, automação desligada: perfil escolhido à mão" }
        if hwpboost == 1, let w = pl1, w >= 55 {
            return pscale == 1 ? "Desempenho máximo ativo: PL1 \(w) W, núcleos P até 4,6 GHz"
                               : "Desempenho ativo: PL1 \(w) W, núcleos P até 3,6 GHz"
        }
        if boostOffUnasked {
            return "Desempenho máximo inativo — boost desligado: PL1 segue em 55 W, mas o macOS pede clock baixo (cerca de 25 W com carga)"
        }
        return "Na tomada, aguardando a automação (cerca de 20 s após o boot ou 3 s após o cabo)"
    }

    /// On AC with the automation on, the boost should be on 90 s after boot (sequence at 20 s, HWP retries to 80 s).
    var boostOffUnasked: Bool {
        loaded && ac == 1 && autoperf == 1 && hwpboost == 0 && ProcessInfo.processInfo.systemUptime > 90
    }

    var fanStatus: String {
        if failsafe { return "Proteção a \(Self.failsafeOn) °C: máximo até baixar a \(Self.failsafeOff) °C" }
        switch fanChoice {
        case .auto: return kextFan == 0 ? "Automático: o EC decide a rotação" : "Indo para o automático"
        case .max: return kextFan == 1 ? "Máximo nas duas ventoinhas" : "Indo para o máximo"
        case .fixed:
            return kextFan == 2 ? "Fixo: CPU \(Int(fixedCPU))%, GPU \(Int(fixedGPU))%"
                                : "O kext voltou ao automático (sem comando por 15 s)"
        case .curve:
            return kextFan == 2 ? "Curva: \(curveDutyNow)% a \(cpuTemp) °C"
                                : "O kext voltou ao automático (sem comando por 15 s)"
        }
    }

    var batteryStatus: String {
        switch battLimit {
        case 1: return "Carga limitada a 80%, para poupar a bateria"
        case 0: return "Carga completa, até 100%"
        default: return "Estado do limite ainda não lido"
        }
    }

    var usbStatus: String {
        switch usbCharge {
        case 0: return "Portas USB sem energia com o notebook desligado"
        case 10, 20, 30: return "Carrega pela USB desligado, até a bateria cair a \(usbCharge)%"
        default: return "Estado da carga USB ainda não lido"
        }
    }

    var keyboardStatus: String {
        switch kbTimeout {
        case 1: return "Luz do teclado apaga após 30 s sem uso"
        case 0: return "Luz do teclado fica acesa"
        default: return "Estado da luz ainda não lido"
        }
    }

    var powerText: String {
        guard let mw = pkgMw else { return "—" }
        return String(format: "%.1f W", Double(mw) / 1000)
    }
}

// MARK: - Views

struct Row: View {
    let label: String
    let value: String
    var body: some View {
        HStack { Text(label); Spacer(); Text(value).monospacedDigit().foregroundStyle(.secondary) }
    }
}

struct Status: View {
    let text: String
    var body: some View {
        Text(text).font(.callout).fixedSize(horizontal: false, vertical: true)
    }
}

struct Titled<Content: View>: View {
    let title: String
    @ViewBuilder let content: Content
    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(title).font(.headline)
            content
        }
    }
}

struct ContentView: View {
    @ObservedObject var m: Model

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Picker("", selection: $m.tab) {
                ForEach(Tab.allCases, id: \.self) { Text($0.rawValue).tag($0) }
            }
            .pickerStyle(.segmented).labelsHidden()
            .onChange(of: m.tab) { _ in m.refresh() }

            if !m.loaded {
                Status(text: "Kext SMCAcerNitro não carregado: os controles ficam desativados.")
                    .foregroundStyle(.red)
            }
            Group {
                switch m.tab {
                case .panel: panel
                case .fans: fans
                case .energy: energy
                case .log: logView
                }
            }
            .disabled(!m.loaded)

            if let e = m.message {
                Text(e).font(.caption).foregroundStyle(.orange).fixedSize(horizontal: false, vertical: true)
            }
            Divider()
            HStack {
                Spacer()
                Button("Sair") { NSApplication.shared.terminate(nil) }
            }
        }
        .padding(14)
        .frame(width: 380)
        .onAppear { m.windowOpen = true; m.refresh() }
        .onDisappear { m.windowOpen = false }
    }

    var panel: some View {
        VStack(alignment: .leading, spacing: 12) {
            Titled(title: "Desempenho") {
                Status(text: m.performanceStatus)
                if m.boostOffUnasked {
                    Button("Ligar o boost agora") { _ = m.write("hwpboost", 1, force: true) }
                }
                Row(label: "Potência do pacote", value: m.powerText)
                if let w = m.pl1 { Row(label: "Limite PL1", value: "\(w) W") }
                Row(label: "Correções do HWP desde o boot", value: "\(m.hwpCount)")
            }
            Divider()
            Titled(title: "Temperaturas e ventoinhas") {
                Row(label: "CPU", value: "\(m.cpuTemp) °C")
                Row(label: "GPU", value: m.gpuTemp == 0 ? "RTX parada" : "\(m.gpuTemp) °C")
                Row(label: "Ventoinha da CPU", value: "\(m.fan0) RPM")
                Row(label: "Ventoinha da GPU", value: "\(m.fan1) RPM")
                Status(text: m.fanStatus).foregroundStyle(.secondary)
            }
            Divider()
            Titled(title: "Ajustes de desempenho") {
                choice("Automação", $m.autoperf, "autoperf",
                       [(1, "Automática na tomada"), (0, "Manual")])
                choice("Núcleos P", $m.pscale, "pscale",
                       [(1, "Até 4,6 GHz"), (0, "Até 3,6 GHz (macOS)")])
                choice("Pedido do macOS", $m.hwpboost, "hwpboost",
                       [(1, "Corrigido a cada 1 s"), (0, "Deixar o macOS decidir")])
                choice("Perfil do firmware", $m.mode, "mode",
                       [(0, "Silencioso"), (1, "Equilibrado"), (4, "Desempenho")])
                Text("Com a automação ligada, o perfil volta a Desempenho no próximo boot, wake ou cabo.")
                    .font(.caption).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
            }
        }
    }

    var fans: some View {
        VStack(alignment: .leading, spacing: 10) {
            Status(text: m.fanStatus)
            Picker("", selection: Binding(get: { m.fanChoice }, set: { m.fanChoice = $0; m.applyFanChoice() })) {
                ForEach(FanChoice.allCases, id: \.self) { Text($0.label).tag($0) }
            }
            .pickerStyle(.segmented).labelsHidden()
            switch m.fanChoice {
            case .fixed:
                slider("CPU", $m.fixedCPU, "fan_cpu")
                slider("GPU", $m.fixedGPU, "fan_gpu")
            case .curve:
                Text("Rotação das duas ventoinhas pela temperatura da CPU (30 a 100%).")
                    .font(.caption).foregroundStyle(.secondary)
                ForEach(m.curve.indices, id: \.self) { i in
                    HStack {
                        Stepper("\(m.curve[i].temp) °C", value: Binding(
                            get: { m.curve[i].temp }, set: { m.curve[i].temp = $0; m.save() }), in: 30...95, step: 5)
                        Stepper("\(m.curve[i].duty)%", value: Binding(
                            get: { m.curve[i].duty }, set: { m.curve[i].duty = $0; m.save() }), in: 30...100, step: 5)
                    }
                    .monospacedDigit()
                }
                Button("Restaurar a curva padrão") { m.curve = defaultCurve; m.save() }
            default:
                EmptyView()
            }
            Text("Em qualquer modo, a \(Model.failsafeOn) °C as ventoinhas vão ao máximo até \(Model.failsafeOff) °C. Ao fechar o app, ou 15 s depois de ele parar, o kext volta ao automático.")
                .font(.caption).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
        }
    }

    var energy: some View {
        VStack(alignment: .leading, spacing: 12) {
            Titled(title: "Bateria") {
                Status(text: m.batteryStatus)
                choice("", $m.battLimit, "battlimit", [(0, "Até 100%"), (1, "Até 80%")])
            }
            Titled(title: "USB com o notebook desligado") {
                Status(text: m.usbStatus)
                choice("", $m.usbCharge, "usbcharge", [(0, "Sem energia"), (10, "Até 10%"), (20, "Até 20%"), (30, "Até 30%")])
            }
            Titled(title: "Luz do teclado") {
                Status(text: m.keyboardStatus)
                choice("", $m.kbTimeout, "kbtimeout", [(0, "Sempre acesa"), (1, "Apaga após 30 s")])
            }
        }
    }

    var logView: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text("kern.acernitro.log: últimas mensagens do kext, em segundos desde o boot.")
                .font(.caption).foregroundStyle(.secondary)
            ScrollView {
                Text(m.log.isEmpty ? "(vazio)" : m.log)
                    .font(.system(.caption, design: .monospaced))
                    .textSelection(.enabled)
                    .frame(maxWidth: .infinity, alignment: .leading)
            }
            .frame(height: 260)
            HStack {
                Button("Atualizar") { m.log = readString("log") ?? "" }
                Button("Copiar") {
                    NSPasteboard.general.clearContents()
                    NSPasteboard.general.setString(m.log, forType: .string)
                }
            }
        }
    }

    /// A segmented choice whose options describe the state; the write is read back by the model.
    func choice(_ title: String, _ value: Binding<Int32>, _ name: String, _ options: [(Int32, String)]) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            if !title.isEmpty { Text(title).font(.caption).foregroundStyle(.secondary) }
            Picker("", selection: Binding(get: { value.wrappedValue },
                                          set: { if m.write(name, $0) { value.wrappedValue = $0 }; m.refresh() })) {
                ForEach(options, id: \.0) { Text($0.1).tag($0.0) }
            }
            .pickerStyle(.segmented).labelsHidden()
        }
    }

    func slider(_ label: String, _ v: Binding<Double>, _ name: String) -> some View {
        HStack {
            Text(label).frame(width: 36, alignment: .leading)
            Slider(value: v, in: 30...100, step: 5) { editing in
                m.dragging = editing
                if !editing { m.write(name, Int32(v.wrappedValue)); m.save() }
            }
            Text("\(Int(v.wrappedValue))%").monospacedDigit().frame(width: 40, alignment: .trailing)
        }
    }
}

#if SELFTEST
// build.sh --test: checks the fan curve math (precondition stays active without -Ounchecked).
@main
struct SelfTest {
    static func main() {
        let c = defaultCurve
        precondition(curveDuty(c, at: 20) == 30)   // below the first point
        precondition(curveDuty(c, at: 50) == 30)
        precondition(curveDuty(c, at: 70) == 55)   // 45 + 20 * 5/10 = 55
        precondition(curveDuty(c, at: 85) == 100)
        precondition(curveDuty(c, at: 99) == 100)  // above the last point
        precondition(curveDuty([CurvePoint(temp: 60, duty: 10), CurvePoint(temp: 60, duty: 120)], at: 60) >= 30)
        precondition(curveDuty(Array(c.reversed()), at: 70) == 55)  // order does not matter
        print("curve OK")
    }
}
#else
@main
struct AcerNitroMenuApp: App {
    @StateObject private var model = Model()

    var body: some Scene {
        MenuBarExtra {
            ContentView(m: model)
        } label: {
            Image(systemName: model.failsafe ? "thermometer.sun.fill" : "fanblades")
            Text(model.loaded ? "\(model.cpuTemp)°" : "--")
        }
        .menuBarExtraStyle(.window)
    }
}
#endif
