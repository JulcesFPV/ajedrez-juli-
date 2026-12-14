import SwiftUI
import WebKit
import AVFoundation

struct ContentView: View {
    var body: some View {
        AjedrezWebView(url: URL(string: "https://julcesfpv.github.io/ajedrez-juli-/")!)
            .ignoresSafeArea()
            .background(Color.black)
            .onAppear {
                DispatchQueue.global(qos: .userInitiated).async {
                    let session = AVAudioSession.sharedInstance()
                    try? session.setCategory(.playback, mode: .default, options: [.mixWithOthers])
                    if #available(iOS 27.0, *) {
                        session.activate(options: []) { _, _ in }
                    } else {
                        try? session.setActive(true)
                    }
                }
            }
    }
}

struct AjedrezWebView: UIViewRepresentable {
    let url: URL
    func makeCoordinator() -> Coordinator { Coordinator() }
    func makeUIView(context: Context) -> WKWebView {
        let cfg = WKWebViewConfiguration()
        cfg.allowsInlineMediaPlayback = true
        cfg.mediaTypesRequiringUserActionForPlayback = []
        cfg.websiteDataStore = .default()
        let web = WKWebView(frame: .zero, configuration: cfg)
        web.isOpaque = false
        web.backgroundColor = .black
        web.scrollView.bounces = false
        web.scrollView.contentInsetAdjustmentBehavior = .never
        web.allowsBackForwardNavigationGestures = false
        web.navigationDelegate = context.coordinator
        if #available(iOS 16.4, *) { web.isInspectable = true }
        web.load(URLRequest(url: url, cachePolicy: .useProtocolCachePolicy))
        context.coordinator.web = web
        return web
    }
    func updateUIView(_ web: WKWebView, context: Context) {}

    final class Coordinator: NSObject, WKNavigationDelegate {
        weak var web: WKWebView?
        func webView(_ webView: WKWebView, didFail navigation: WKNavigation!, withError error: Error) { showOffline(webView) }
        func webView(_ webView: WKWebView, didFailProvisionalNavigation navigation: WKNavigation!, withError error: Error) { showOffline(webView) }
        private func showOffline(_ webView: WKWebView) {
            let html = "<html><body style='background:#0b1020;color:#fff;font:20px -apple-system;text-align:center;padding-top:40vh'>Sin internet 😕<br><br><button style='font-size:20px;padding:12px 24px;border-radius:14px' onclick=\"location.href='https://julcesfpv.github.io/ajedrez-juli-/'\">Reintentar</button></body></html>"
            webView.loadHTMLString(html, baseURL: URL(string: "https://julcesfpv.github.io/"))
        }
    }
}
