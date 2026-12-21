# ZoomPanAutocad

Prototype d’application Windows pour AutoCAD LT 2026 avec un pavé tactile Precision.

## Gestes

- **Zoom** : pincer à deux doigts, équivalent à **Ctrl + molette**.
- **Déplacement** : glisser ou défiler à deux doigts sans modificateur, équivalent à **molette seule**.
- Avec une souris physique : **Ctrl + molette** pour le zoom et **molette seule** pour le déplacement.
- Le curseur physique reste immobile pendant le déplacement à deux doigts.
- Le bouton de la fenêtre permet d’activer ou de désactiver l’application.

Consultez le [guide d’utilisation](docs/USAGE.md) pour l’installation, le dépannage et les limites.

L’application utilise les messages Windows standard de molette et le modificateur Ctrl pour distinguer le pincement du déplacement. Elle ne capture pas les rapports HID bruts du pavé et ne reproduit pas tous les gestes du trackpad Mac. La rotation de vue n’est pas prise en charge.

## Compilation sous Windows

Prérequis : Windows 10/11 x64, CMake 3.20 ou supérieur et un compilateur C++17 compatible Windows.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Lancer `build\ZoomPanAutocad.exe`, puis placer AutoCAD LT au premier plan.

## Tests du moteur de gestes

Les tests du moteur sont indépendants de Windows :

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## Validation matérielle

Le prototype doit être testé avec le pavé Precision du Dell Precision 7670 et AutoCAD LT 2026. La compilation et les tests du moteur ne valident pas l’interaction réelle avec AutoCAD.
