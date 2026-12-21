# Guide d’utilisation

## Prérequis

- Windows 10 ou 11 x64
- Un pavé tactile compatible Windows Precision Touchpad
- AutoCAD LT 2026
- L’application `ZoomPanAutocad.exe` compilée

## Utilisation

1. Lancer `ZoomPanAutocad.exe`.
2. Vérifier que le bouton indique **Désactiver**, ce qui signifie que l’application est active.
3. Placer AutoCAD LT au premier plan.
4. Utiliser les gestes suivants :
   - **Zoom** : défilement vertical à deux doigts, sans **Maj**.
   - **Déplacement vertical** : **Maj + défilement vertical**.
   - **Déplacement horizontal** : **Maj + défilement horizontal**.

## Dépannage

- Si le déplacement ne fonctionne pas, vérifier que **Maj** est maintenu pendant le défilement et que AutoCAD LT est bien au premier plan.
- Si le zoom ne fonctionne pas, vérifier dans **Paramètres → Bluetooth et appareils → Pavé tactile** que le défilement et le zoom sont activés.
- Si l’application semble inactive, cliquer sur le bouton pour la réactiver.

## Journal de diagnostic

L’application écrit les événements reçus dans `C:\Users\<utilisateur>\AppData\Local\Temp\ZoomPanAutocad.log`.

Pour diagnostiquer un geste qui ne fonctionne pas, lance l’application, effectue un défilement à deux doigts dans AutoCAD LT, puis copie le contenu de ce fichier.

## Limites

L’application utilise les messages Windows standard de molette. Elle ne capture pas les rapports HID bruts du pavé et ne reproduit pas tous les gestes du trackpad Mac. La rotation de vue n’est pas prise en charge. Un test avec le Dell Precision 7670 et AutoCAD LT 2026 reste nécessaire.
