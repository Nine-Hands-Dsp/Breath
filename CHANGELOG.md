# Breath - historique des modifications

## 1.2.1 (25 déc. 2026)
- Une taille de fenêtre changée à la main (menu Plugin Size ou coin tiré à la souris) vaut tant que la session est ouverte, même si la fenêtre est fermée puis rouverte. Elle n'est plus enregistrée : à la réouverture du projet, la fenêtre est à la taille par défaut.

## 1.2.0 (25 déc. 2026)
- La fenêtre s'ouvre tout de suite à la bonne taille : la taille par défaut choisie, jamais une autre avant.
- Une taille changée dans une fenêtre (menu Plugin Size ou coin tiré à la souris) est gardée, à la taille exacte, et enregistrée avec le projet.
- Default Size : une taille par défaut pour ce plugin (This Plugin) ou pour tous les plugins NINE HANDS | DSP (All My Plugins). Le dernier choix gagne : il s'applique à toutes les fenêtres, dans tous les projets.
- Un preset rappelé ou une annulation ne change jamais la taille d'une fenêtre.

## 1.1.7 (25 déc. 2026)
- Barre de presets : les flèches ◀ ▶ restent toujours affichées, même pendant un réglage, et un clic agit aussi à ce moment-là.
- Le menu des presets s'ouvre centré sur la barre.
- L'écran des presets n'est plus jamais vide.
- Taille par défaut de la fenêtre : elle est gardée dans tous les cas (projet rouvert, chaîne ou preset rappelé), et les fenêtres déjà ouvertes la suivent.
- Menus communs avec une majuscule à chaque mot.

## 1.1.6 (25 déc. 2026)
- Nouveau moteur MID AIR / HIGH AIR : dosage des aigus plus précis à tous les niveaux et à toutes les positions des potards (jusqu'à 6 dB de différence sur les attaques, moins de 1 dB sur les sons tenus).
- MID AIR freine les attaques immédiatement ; HIGH AIR les freine en deux temps, plus fermement quand le potard est poussé.
- MID AIR, HIGH AIR et TRIM répondent au potard en 1,3 ms.
- Charge processeur réduite.

## 1.1.5 (25 déc. 2026)
- MID AIR et HIGH AIR réagissent de nouveau au niveau du signal : beaucoup d'air sur un passage calme, peu sur un passage fort (MID AIR 100 % : +12 dB vers 5 kHz à −40 dBFS, +2 dB à −10 dBFS ; HIGH AIR 100 % : jusqu'à +22 dB en haut du spectre).
- MID AIR freine les attaques en moins d'une milliseconde ; HIGH AIR en quelques millisecondes, avec un retour plus court.
- Écran : les arcs MID et HIGH vont de 0 à +24 dB (+12 dB avant).

## 1.1.4 (24 déc. 2026)
- TRIM de −12 à 0 dB (0 dB à fond, réglage par défaut) au lieu de −12 à +12 dB ; la jauge part du minimum comme celles de MID AIR et HIGH AIR. Les réglages enregistrés au-dessus de 0 dB sont ramenés à 0 dB.

## 1.1.3 (24 déc. 2026)
- MID AIR et HIGH AIR : nouvelle courbe sur toute la course (montée des aigus dès 2 kHz jusqu'à +10,6 dB à 100 %, léger creux vers 1,3 kHz, grave +0,6 dB ; HIGH AIR jusqu'à +3 dB de plus tout en haut).
- Son propre : plus de distorsion ajoutée ni de compression.
- TRIM suit le potard en 3 ms (31 ms avant).
- Suréchantillonnage sur OFF par défaut pour les nouvelles instances : aucune latence.
- Preset « Full Fresh » renommé « Full Air ».

## 1.1.2 (20 déc. 2026)
- Nom de fabricant « Nine Hands DSP » au lieu de « NINE HANDS | DSP » : REAPER range désormais le plugin dans le dossier « Nine Hands DSP » (il coupait l'ancien nom au « | » et affichait « NINE HANDS »). Les projets existants retrouvent le plugin normalement.

## 1.1.1 (18 déc. 2026)
- Potards : flou de mouvement retiré (rond repère toujours net) ; règle reportée dans les skills.
- Bouton SAMPLE (suréchantillonnage) : OFF (libellé gris) > 2X (bleu) > 4X (bleu) > OFF. Le réglage « Oversampling » s'appelle Off / 2x / 4x dans le DAW et le menu.
- Bords crénelés : les images des boutons POWER / LINK / SAMPLE, de la LED CLIP et de l'ombre des VU étaient réduites jusqu'à x6,7 à chaque affichage (rééchantillonnage bilinéaire seul : bords en escalier). Elles sont maintenant réduites une fois à leur taille réelle, par le timer, puis dessinées à 1:1.
- Échelle d'écran réelle (DPI Windows 125 / 150 %, Retina) relevée dans le contexte de dessin : potards, boutons et châssis ne sont plus agrandis à l'affichage quand l'hôte annonce une autre échelle.

## 1.1.0 (18 déc. 2026)

Interface (nouveau design)
- Châssis du design en image (jeu @2x réduit une fois à la résolution réelle de l'écran, reconstruit par le timer, jamais dans paint).
- Fenêtre au ratio du design 2350 x 1800 : 60 % = 705 x 540 (taille par défaut et minimale), 75 % = 881 x 675, 100 % = 1175 x 900, jusqu'à 150 %. Les hauteurs ne changent pas.
- Potards MID AIR, HIGH AIR et TRIM : pile Knobsmith (couronne et centre tournent, reflet fixe éclairé en haut à gauche), rond repère vectoriel de la couleur de la jauge, flou de mouvement du repère selon la vitesse, jauges à dégradé calculé le long de la courbe (026C9B > 0095E5 > 00B1FF ; TRIM bipolaire depuis 12 h). Calques réduits à la taille de l'écran avant rotation (net à toutes les tailles).
- Boutons POWER, LINK et 2X à ressort (« pression douce », 9 images), bascule au relâchement ; clic droit sur POWER / LINK = MIDI Learn. Le bouton 2X fait défiler 1X > 2X > 4X (libellé dynamique) ; clic droit = menu principal.
- VU de sortie RMS (gauche / droite) avec le dégradé et les graduations du design, PEAK (crête maxi, en dBFS) et RMS en chiffres, LED CLIP (allumée 1,5 s après un écrêtage, halo dosé par Glow). Un clic dans la zone OUTPUT remet PEAK et CLIP à zéro.
- Textes dynamiques en Poppins Medium 30 px centrés sur l'encre (« 50% », « 0 dB », « +1.5 dB »).
- Barre de presets dans l'écran du haut ; la ligne d'état remplace le nom pendant 2,5 s (jamais les deux en même temps).
- Écran « air » animé conservé, dessiné dans le grand verre noir du design.
- Le texte « OVERSAMPLING 2X », l'ancien vu-mètre (trait de crête, maintien, zone ambre) et le logo vectoriel (désormais dans le châssis) sont retirés.

Audio / DSP (relecture complète du moteur, mesures identiques à la 1.0.x : +10 / +12 dB sur les détails faibles, ~+2 dB sur les aigus forts, 0,000 dB à 0 %)
- Changement de suréchantillonnage : le son repartait du silence pendant 30 ms (trou audible) ; il part maintenant du signal direct.
- Changement de preset : les réglages passaient d'abord tous à leur valeur par défaut puis à celle du preset (un bloc audio intermédiaire, creux de niveau). Chaque réglage va maintenant directement à sa valeur finale ; seuls ceux qui changent sont envoyés à l'hôte.
- Changement de preset détecté par un compteur du processeur (presetSerial) au lieu de « plus de 2 réglages dans la même image » : plus d'étoile « modifié » ni de ligne d'état parasite, même si un preset ne change qu'un ou deux réglages.
- Mesure RMS : interface fermée, la somme s'accumulait sans fin (première valeur fausse à l'ouverture) ; elle est bornée à environ la dernière seconde, et l'ajout se fait sans perte quand l'interface lit en même temps.

Projet
- JUCE 8.0.15 téléchargé en zip (plus de clonage git), ou dossier JUCE/ local, ou -DJUCE_DIR.
- Scripts build_windows.bat (option install) et build_macos.sh ; résultat dans dist/Breath.vst3.
- Workflow GitHub : plus d'étape notice (la notice reste en local).

## 1.0.3 (6 déc. 2026)
- Changement de preset (flèches, menu, A / B, MIDI) : le nom du preset s'affiche tout de suite, sans ligne d'état d'un réglage ni étoile « modifié » (plus de 2 réglages qui bougent dans la même image = changement de preset).

## 1.0.2 (6 déc. 2026)
- Vu-mètres : plus de scintillement. REAPER envoie l'audio par paquets : quand aucun paquet n'arrivait entre deux images, les vu-mètres retombaient puis remontaient à l'image suivante. Ils gardent maintenant la dernière valeur reçue en attendant le paquet suivant (jusqu'à ~165 ms).

## 1.0.1 (30 nov. 2026)
- Taille de la fenetre : a chaque ouverture d'un projet, d'une chaine ou d'un preset, la fenetre s'ouvre a la taille par defaut choisie (clic droit > Plugin size > Default size). Une taille choisie pour une seule fenetre reste valable jusqu'a la fermeture de REAPER.

