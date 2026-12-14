# App de iPhone «Juli ajedrez»

App nativa (SwiftUI) que abre el ajedrez de https://julcesfpv.github.io/ajedrez-juli-/ a pantalla completa, con sonido y voz aunque el iPhone esté en silencio. Las mejoras del ajedrez llegan solas, sin reinstalar.

Aquí solo están los archivos fuente. El proyecto de Xcode está en el Mac: `Documents/PlatformIO/app_xcode/Juli ajedrez/`.

- `ContentView.swift`: vista web y pantalla «Sin internet».
- `Juli_ajedrezApp.swift`: punto de entrada.
- `Assets.xcassets/AppIcon.appiconset`: icono con la cara de Juli (1024×1024).

Para armarlo desde cero: Xcode → New Project → iOS App (SwiftUI), nombre «Juli ajedrez». Luego reemplaza estos dos archivos y el AppIcon, elige tu equipo en Signing y dale a ▶.
