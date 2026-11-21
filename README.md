# Breath — NINE HANDS | DSP

Processeur d'aigus dynamique VST3 (Windows et macOS), dans l'esprit de Fresh Air : deux réglages, MID AIR et HIGH AIR, pour ajouter de la présence et de l'air sans dureté, sur une voix, un instrument ou un mix entier.

<p align="center">
  <a href="https://github.com/Nine-Hands-Dsp/Breath/releases/latest/download/Breath-VST3-Windows.zip"><img alt="Télécharger pour Windows" src="https://img.shields.io/badge/%E2%AC%87%20T%C3%A9l%C3%A9charger-Windows-0078D6?style=for-the-badge"></a>
  <a href="https://github.com/Nine-Hands-Dsp/Breath/releases/latest/download/Breath-VST3-macOS.zip"><img alt="Télécharger pour macOS" src="https://img.shields.io/badge/%E2%AC%87%20T%C3%A9l%C3%A9charger-macOS-111111?style=for-the-badge&logo=apple&logoColor=white"></a>
  <br>
  <a href="https://github.com/Nine-Hands-Dsp/Breath/releases/latest/download/Breath-Notice.pdf"><img alt="Télécharger la notice (PDF)" src="https://img.shields.io/badge/%F0%9F%93%96%20Notice-PDF-919496?style=for-the-badge"></a>
  <br>
  <a href="https://github.com/Nine-Hands-Dsp/Breath/releases/latest"><img alt="Dernière version" src="https://img.shields.io/github/v/release/Nine-Hands-Dsp/Breath?label=derni%C3%A8re%20version&color=2f9be8"></a>
</p>

## Fonctions

- **Moteur façon « Dolby A trick »** : comme l'encodeur Dolby A utilisé seul en studio, chaque bande ajoute au signal direct une voie latérale compressée dont la sortie plafonne. Les détails faibles (souffle, consonnes légères, queues de reverb, attaques douces) sont remontés jusqu'à +10 / +12 dB, les aigus forts (sifflantes, cymbales) d'environ +2 dB seulement : de la brillance sans dureté.
- **MID AIR** : présence, bande 3 - 9 kHz.
- **HIGH AIR** : air, au-dessus de 9 kHz.
- **Part « exciter »** : un écrêteur doux sur la voie latérale ajoute des harmoniques fines sur les attaques ; une petite part statique (cloche large à 5 kHz, plateau à 12 kHz) garde un peu d'air sur les passages forts.
- **Bandes en phase** : séparation Linkwitz-Riley, la voie latérale s'ajoute sans creux aux fréquences de coupure. Neutre à 0 % (0,000 dB).
- **LINK** : les deux réglages bougent ensemble en gardant leur écart (souris, automation ou MIDI).
- **TRIM** de sortie ±12 dB, vumètre de sortie crête + RMS, témoin d'écrêtage.
- **Liaison stéréo** (l'image ne bouge pas), suréchantillonnage 1x / 2x / 4x (2x par défaut, 4 échantillons de latence).
- **Presets et pilotage** : 14 presets d'usine (voix, guitares, batterie, bus, master), sauvegarde de vos presets (`Documents/Nine Hands DSP/Breath`), MIDI Learn sur tous les réglages (aucun CC par défaut), fenêtre de 60 à 150 %, réglage Glow.

## Installation

Les boutons ci-dessus téléchargent toujours la dernière version.

- **Windows** : décompresser et copier `Breath.vst3` dans `C:\Program Files\Common Files\VST3`.
- **macOS** : décompresser et copier `Breath.vst3` dans `~/Library/Audio/Plug-Ins/VST3` (le plugin est signé ad hoc ; au premier lancement, autoriser si besoin dans Réglages Système > Confidentialité et sécurité).

Dans Reaper, le plugin apparaît sous le nom **Breath (NINE HANDS | DSP)**.

## Compilation

JUCE 8.0.15 (récupéré par CMake) :

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

`tools/render` compile le plugin sous Linux, mesure le moteur (gain selon le niveau, réponse en fréquence, harmoniques et repliement, gain réel sur de la musique, LINK, latence, charge processeur) et exporte des captures de l'interface (`BreathRender gif` : rotation d'un potard).

Anti-gel v2 : rendu logiciel sous Windows, fond précalculé hors `paint()`, chien de garde du rafraîchissement, aucun appel à l'hôte depuis le thread audio.
