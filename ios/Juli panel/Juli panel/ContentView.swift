import SwiftUI
import WebKit

/// Las dos páginas de Juli. Se cargan desde GitHub Pages, así la app
/// recibe sola las mejoras sin tener que reinstalarla.
enum Pagina: String, CaseIterable, Hashable {
    case panel, ojos

    static let sitio = "https://julcesfpv.github.io/ajedrez-juli-/"

    var url: URL { URL(string: Self.sitio + rawValue + "/")! }
    var titulo: String { self == .panel ? "Panel" : "Caras" }
    var icono: String { self == .panel ? "slider.horizontal.3" : "face.smiling" }
    /// Mismo fondo que cada página, para que la barra de estado no desentone.
    var fondo: Color {
        self == .panel
            ? Color(red: 0x0C / 255, green: 0x11 / 255, blue: 0x14 / 255)
            : Color(red: 0x0D / 255, green: 0x2A / 255, blue: 0x33 / 255)
    }

    /// Devuelve la página si el enlace es de una de las dos pestañas.
    init?(enlace: URL) {
        guard let p = Pagina.allCases.first(where: { enlace.absoluteString.hasPrefix($0.url.absoluteString) })
        else { return nil }
        self = p
    }
}

struct ContentView: View {
    @State private var actual: Pagina = .panel

    var body: some View {
        TabView(selection: $actual) {
            ForEach(Pagina.allCases, id: \.self) { p in
                Tab(p.titulo, systemImage: p.icono, value: p) {
                    PantallaWeb(pagina: p) { actual = $0 }
                }
            }
        }
        .tint(.cyan)
        .preferredColorScheme(.dark)
    }
}

struct PantallaWeb: View {
    let pagina: Pagina
    let cambiar: (Pagina) -> Void
    @State private var sinInternet = false
    @State private var intento = 0

    var body: some View {
        ZStack {
            pagina.fondo.ignoresSafeArea()
            VistaWeb(pagina: pagina, intento: intento, sinInternet: $sinInternet, cambiar: cambiar)
                .ignoresSafeArea(edges: .bottom)
                .opacity(sinInternet ? 0 : 1)
            if sinInternet {
                ContentUnavailableView {
                    Label("No se pudo cargar", systemImage: "wifi.slash")
                } description: {
                    Text("Revisa el internet del iPhone y vuelve a intentar.")
                } actions: {
                    Button("Reintentar") { intento += 1 }
                        .buttonStyle(.borderedProminent)
                }
            }
        }
    }
}

struct VistaWeb: UIViewRepresentable {
    let pagina: Pagina
    let intento: Int
    @Binding var sinInternet: Bool
    let cambiar: (Pagina) -> Void

    func makeCoordinator() -> Coordinator { Coordinator(self) }

    func makeUIView(context: Context) -> WKWebView {
        let cfg = WKWebViewConfiguration()
        cfg.allowsInlineMediaPlayback = true
        cfg.websiteDataStore = .default() // aquí quedan guardadas las animaciones y los ajustes
        let web = WKWebView(frame: .zero, configuration: cfg)
        web.isOpaque = false
        web.backgroundColor = .clear
        web.scrollView.backgroundColor = .clear
        web.navigationDelegate = context.coordinator
        web.isInspectable = true
        web.load(URLRequest(url: pagina.url))
        return web
    }

    func updateUIView(_ web: WKWebView, context: Context) {
        let c = context.coordinator
        c.vista = self
        if c.intento != intento {
            c.intento = intento
            web.load(URLRequest(url: pagina.url))
        }
    }

    final class Coordinator: NSObject, WKNavigationDelegate {
        var vista: VistaWeb
        var intento: Int

        init(_ v: VistaWeb) { vista = v; intento = v.intento }

        func webView(_ web: WKWebView, decidePolicyFor accion: WKNavigationAction,
                     decisionHandler: @escaping @MainActor (WKNavigationActionPolicy) -> Void) {
            guard accion.navigationType == .linkActivated, let url = accion.request.url else {
                return decisionHandler(.allow)
            }
            switch Pagina(enlace: url) {
            case vista.pagina?:
                decisionHandler(.allow)
            case let otra?:
                decisionHandler(.cancel)
                vista.cambiar(otra)
            case nil: // el ajedrez y otros sitios se abren en Safari
                decisionHandler(.cancel)
                UIApplication.shared.open(url)
            }
        }

        func webView(_ web: WKWebView, didFinish navigation: WKNavigation!) { vista.sinInternet = false }

        func webView(_ web: WKWebView, didFail navigation: WKNavigation!, withError error: Error) { fallo(error) }

        func webView(_ web: WKWebView, didFailProvisionalNavigation navigation: WKNavigation!, withError error: Error) { fallo(error) }

        func webViewWebContentProcessDidTerminate(_ web: WKWebView) { web.reload() }

        private func fallo(_ error: Error) {
            if (error as NSError).code == NSURLErrorCancelled { return }
            vista.sinInternet = true
        }
    }
}

#Preview { ContentView() }
