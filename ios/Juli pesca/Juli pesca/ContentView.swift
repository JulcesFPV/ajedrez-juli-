import SwiftUI
import WebKit
import AVFoundation

/// El juego vive en GitHub Pages: las mejoras llegan solas, sin reinstalar la app.
private let paginaPesca = URL(string: "https://julcesfpv.github.io/ajedrez-juli-/pesca/")!
private let fondoMar = Color(red: 0x06 / 255, green: 0x22 / 255, blue: 0x2E / 255)

struct ContentView: View {
    @State private var sinInternet = false
    @State private var intento = 0

    var body: some View {
        ZStack {
            fondoMar.ignoresSafeArea()
            PescaWebView(intento: intento, sinInternet: $sinInternet)
                .ignoresSafeArea()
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
        .tint(.cyan)
        .preferredColorScheme(.dark)
        .onAppear(perform: activarSonido)
    }

    /// Permite que Juli hable aunque el iPhone esté en silencio.
    private func activarSonido() {
        DispatchQueue.global(qos: .userInitiated).async {
            let sesion = AVAudioSession.sharedInstance()
            try? sesion.setCategory(.playback, mode: .default, options: [.mixWithOthers])
            if #available(iOS 27.0, *) {
                sesion.activate(options: []) { _, _ in }
            } else {
                try? sesion.setActive(true)
            }
        }
    }
}

struct PescaWebView: UIViewRepresentable {
    let intento: Int
    @Binding var sinInternet: Bool

    func makeCoordinator() -> Coordinator { Coordinator(self) }

    func makeUIView(context: Context) -> WKWebView {
        let cfg = WKWebViewConfiguration()
        cfg.allowsInlineMediaPlayback = true
        cfg.mediaTypesRequiringUserActionForPlayback = []
        cfg.websiteDataStore = .default() // aquí quedan la partida y los ajustes
        let web = WKWebView(frame: .zero, configuration: cfg)
        web.isOpaque = false
        web.backgroundColor = .clear
        web.scrollView.backgroundColor = .clear
        web.scrollView.bounces = false
        web.scrollView.contentInsetAdjustmentBehavior = .never
        web.navigationDelegate = context.coordinator
        web.isInspectable = true
        web.load(URLRequest(url: paginaPesca))
        return web
    }

    func updateUIView(_ web: WKWebView, context: Context) {
        let c = context.coordinator
        c.vista = self
        if c.intento != intento {
            c.intento = intento
            web.load(URLRequest(url: paginaPesca))
        }
    }

    final class Coordinator: NSObject, WKNavigationDelegate {
        var vista: PescaWebView
        var intento: Int

        init(_ v: PescaWebView) { vista = v; intento = v.intento }

        // Los enlaces a otras páginas de Juli se abren en Safari, para no perder el juego.
        func webView(_ web: WKWebView, decidePolicyFor accion: WKNavigationAction,
                     decisionHandler: @escaping @MainActor (WKNavigationActionPolicy) -> Void) {
            if accion.navigationType == .linkActivated, let url = accion.request.url {
                decisionHandler(.cancel)
                UIApplication.shared.open(url)
            } else {
                decisionHandler(.allow)
            }
        }

        // Una página de error del servidor (404, 500…) se trata igual que no tener internet.
        func webView(_ web: WKWebView, decidePolicyFor respuesta: WKNavigationResponse,
                     decisionHandler: @escaping @MainActor (WKNavigationResponsePolicy) -> Void) {
            if respuesta.isForMainFrame, let http = respuesta.response as? HTTPURLResponse, http.statusCode >= 400 {
                vista.sinInternet = true
                decisionHandler(.cancel)
            } else {
                decisionHandler(.allow)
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
