# Breath — intégration de la nouvelle interface (JUCE 8)

Référence visuelle : `reference/Breath_Render_v035.png` · carte annotée : `reference/Breath_annotated_map.png`
Spécification chiffrée (source de vérité) : `spec/breath_ui_spec.json`
Dépôt analysé : `Nine-Hands-Dsp/Breath` @ `fbb6ec5` (2026-12-10), JUCE 8.0.15.

> **Ce qui a été vérifié, et ce qui ne l'a pas été.**
> Vérifié : (1) en recomposant les calques *uniquement à partir de la spec et des assets* (moteur Chromium, mêmes règles que le code C++), on retrouve le rendu de référence avec un écart moyen de 0,08 / 255 (3 139 pixels sur 4,2 M dépassent 24/255 : uniquement des bords anti-aliasés) ; le niveau des VU, les centrages de texte (encre à ±1 px) et les positions LED / icônes sont exacts ; (2) `BreathSkin.h` et `BreathSkinView.h` passent `g++ -fsyntax-only` contre les en-têtes JUCE 8.0.8.
> **Non vérifié** : compilation complète / édition de liens, exécution dans un hôte, rendu JUCE réel (le moteur d'anti-aliasing diffère légèrement de Chromium), Windows / macOS. Compter une passe de recette (§10).

---------------------------------------------------------------------------------------------------

## 1. Ce que contient le paquet

```
assets/        chassis_1x|2x.png        fond complet SANS éléments dynamiques (2350x1800 / 4700x3600)
               knob_big_1x|2x_<calque>.png   pile Knobsmith MID/HIGH AIR : couronne, centre, reflet (340 / 680 px)
               knob_trim_1x|2x_<calque>.png  pile Knobsmith TRIM : couronne, centre, reflet (170 / 340 px)
               knob_masters/knob_<calque>_800.png  calques d'origine 800x800 (pour regénérer d'autres tailles)
               button_frames_1x|2x.png  9 images de pression (180x115 design px chacune), fond transparent
               vu_slot_overlay_1x|2x.png ombre interne à poser sur la partie remplie des barres VU
               led_off|on_1x|2x.png     LED éteinte (-2,3 stops linéaires) / allumée ; masters 1024 px
               icon_power.svg, icon_link.svg, icon_oversampling.svg   icônes noires (#000) à recolorer
third_party/Knobsmith/  règles d'intégration du potard (REGLES_INTEGRATION.txt), potard.json, potard.knob, vérification 0/37/90°, Knobsmith_JUCE.h d'origine (référence seulement : il utilise le filmstrip et d'autres identifiants BinaryData ; `BreathSkin.h::drawKnob` reprend sa logique de calques)
fonts/         Poppins Regular / Medium / 700 (déjà dans le dépôt : ne pas dupliquer si identiques)
source/        BreathSkin.h (fonctions de dessin + ressort + SkinButton), BreathSkinView.h (assemblage)
spec/          breath_ui_spec.json
reference/     rendu de référence (PNG/SVG), carte annotée, états de test
docs/          ce document
```

## 2. Changements par rapport à l'éditeur actuel (à lire en premier)

| Sujet | Éditeur actuel | Nouvelle interface |
|---|---|---|
| Taille / ratio | `kW×kH = 780×540` (= 60 % de 1300×900), ratio 1,444 | **ratio 2350:1800 = 1,3056**. 100 % = **1175×900** ; 60 % = **705×540** ; 75 % = 881×675 ; 150 % = 1763×1350. Les **hauteurs sont identiques** (540/675/900/1350), seule la largeur change. |
| Échelle | `sc() = getWidth()/kW` (coordonnées en 780 px) | `s = getWidth()/2350` : toutes les coordonnées de ce document sont en « design px » |
| Rendu | 100 % procédural | fond = bitmap ; potards = bitmap + jauges vectorielles ; boutons = frames |
| Potards | `Knob::paint` (anneau fin, halo, repère) | pile Knobsmith (couronne + centre tournent, reflet fixe) + rond repère vectoriel + jauge vectorielle 12 px (TRIM 6 px) |
| Mètre | `Meter` : barre RMS + trait de crête + maintien, ambre > −6 dB, courbe `((dB+60)/60)^1.6` | barre RMS pleine, dégradé 026C9B → rouge, graduations imprimées (§6) |
| Chiffres | police mono (`IBMPlexMono-SemiBold`) | **Poppins Medium 30 px** (le mockup) |
| 2X / SAMPLE | texte « OVERSAMPLING 2X » | bouton 2X + libellé SAMPLE (§8) |

**Note de taille** : une version antérieure utilisait `knob.png` à 342,14 px ; avec les calques Knobsmith l'affichage est 340 px (= 2 × 170, cercle bleu exact). Le rendu de référence est la v032.

**Conséquence** : `kW`, `kH`, `kMaxW`, `kMaxH`, la table des tailles (`60/75/100 %`) et les `setBounds` des sous-composants sont à remplacer. Le contrôleur de ratio (`WindowMinSize`, `setResizeLimits`) doit utiliser 2350:1800.
Tailles recommandées : `kW=705, kH=540, kMaxW=1763, kMaxH=1350` ; largeurs de la table : `{705, 881, 1175}` (la hauteur se déduit par `w*kH/kW` comme aujourd'hui).

## 3. Repère, échelle, haute densité

* Repère : origine en haut à gauche, y vers le bas, unité = design px (mockup 2350×1800). Le cadre orange FF9100 n'est **jamais** dessiné.
* `s = componentWidth / 2350`. Dessiner avec `g.addTransform (AffineTransform::scale (s))` puis les coordonnées design.
* Choix des bitmaps : prendre le jeu `_2x` si `s × scaleÉcran > 1` (sinon `_1x`) — `BreathSkin::useHiResSprites`. À 100 % (1175 px, s = 0,5) le `_1x` est déjà réduit 2×. Chargement conseillé : `_2x` partout puis réduction (simple, net), `_1x` si la mémoire compte.
* Toutes les images sont en **sRGB, alpha non prémultiplié** (PNG). Utiliser `Graphics::highResamplingQuality`.

## 4. Ordre des calques (z)

| z | Calque | Type | Détail |
|---|---|---|---|
| 0 | `chassis` | bitmap | fond, panneaux, bevels, creux (écran principal, écran Presets, fentes VU), découpes boutons/LED, ombres de contact des potards, **disque noir sous chaque bouton et sous la LED**, textes statiques, logos, graduations VU, tirets de LINK |
| 1 | potards | calques + vectoriel | §5 : couronne, centre, reflet (fixe), rond repère ; centré sur le centre du potard |
| 2 | jauges | vectoriel | §5 |
| 3 | barres VU | vectoriel + bitmap | §6 |
| 4 | boutons | frames | §8 |
| 5 | icônes des boutons | SVG | recolorées par l'état |
| 6 | LED | bitmap | §7 |
| 7 | textes dynamiques | vectoriel | §9 |

L'**écran principal noir** (77,242 – 1698,5×896) et l'**écran Presets** (creux 1029,5 / 54,5 – 786×71) ne contiennent que leur creux / verre dans le chassis. Leur contenu (composant `Screen` actuel, nom du preset, flèches, statut) se dessine par-dessus ; le **reflet du verre** de l'écran principal est dans le chassis → s'il faut qu'il passe *par-dessus* le contenu animé, demander l'export du reflet en calque séparé (non fait : le contenu n'est pas encore conçu).

## 5. Potards et jauges

Géométrie (design px) :

| Potard | Paramètre | Centre | Rayon zone | Corps (bitmap) | Rayon jauge | Épaisseur |
|---|---|---|---|---|---|---|
| MID AIR | `midAir` 0–100 % | (572,5 ; 1368) | 170 | 342,14 | 144,5 | 12 |
| HIGH AIR | `highAir` 0–100 % | (1280 ; 1368) | 170 | 342,14 | 144,5 | 12 |
| TRIM | `trim` −12…+12 dB | (2083,75 ; 1283) | 85 | 171,07 | 72,25 | 6 |

* **Angles (convention JUCE : radians, 0 = 12 h, horaire)** : départ 225° (7 h 30) = `5π/4`, course 270° = `3π/2`. C'est la même plage que l'`angleOf` actuel (−135° → +135° depuis 12 h).
* **AIR (unipolaire)** : arc de `départ` à `départ + course × valeur01`, `PathStrokeType (12, curved, rounded)` → **bouts ronds** aux deux extrémités (la jauge n'est jamais « découpée », c'est un arc plus court).
* **Couleur des jauges = dégradé calculé le long de la courbe**, en fonction de la valeur sur l'échelle complète (pas du chemin parcouru) : AIR `0 % → 026C9B`, `50 % → 0095E5`, `100 % → 00B1FF` ; TRIM `neutre → 026C9B`, `±6 dB → 0095E5`, `±12 dB → 00B1FF` (symétrique). Interpolation linéaire (`gaugeRamp`). L'arc visible n'en montre que le début, donc sa pointe a toujours la couleur exacte du niveau. Les dégradés horizontaux d'Illustrator (`Breath_Grad_v004.svg`) ne sont **pas** utilisés (voir §5 bis). Rendu : segments de 1,5° (bouts droits) qui se recouvrent de 0,1°, plus un disque à chaque extrémité pour les bouts ronds (`strokeRampArc`). *JUCE n'a pas de dégradé conique : mettre les jauges en cache dans un `Image` (3 jauges × ≤ 180 segments par image sinon).*
* **Valeur 0 %** : la jauge est un **rond plein de 12 px** (6 px pour TRIM) au point de départ, en `026C9B` ; le rond repère a **la même couleur**.
* **TRIM (bipolaire)** : neutre à 12 h. Angle = `12 h + 135° × (dB/12)`. L'arc part de 12 h vers la valeur ; couleur = rampe avec `f = |dB|/12`. **Au neutre : rond de 6 px `026C9B` en (2083,75 ; 1210,75)** ; le rond repère a la même couleur.
* **Pile de calques (potard Knobsmith, règles d'origine dans `third_party/Knobsmith/REGLES_INTEGRATION.txt`)** : 3 PNG RGBA 800×800 utilisés, de bas en haut `couronne` (**tourne**) → `centre` (**tourne**) → `reflet` (**FIXE**), puis le **rond repère** dessiné en vectoriel (**tourne**). Le 4ᵉ calque d'origine (`indicateur`) n'est plus utilisé : voir ci-dessous. Pivot = centre exact ; 0 = 12 h ; sens horaire ; plage −135° … +135°.
  * Les 800 px occupent **exactement le cercle bleu 1769A0** : taille d'affichage = `2 × rayon de zone` (**340** design px pour MID/HIGH AIR, **170** pour TRIM). Les images fournies sont déjà prédimensionnées (`_1x` = 340/170 px, `_2x` = 680/340 px) : on ne rééchantillonne que les calques qui tournent, une seule fois (`highResamplingQuality`).
  * **Rotation** (rad) : AIR `270°·(valeur01 − 0,5)` ; TRIM `135°·(dB/12)`. À 50 % (ou 0 dB) la pile est à 0° : le rond repère est à 12 h et la jauge se termine sous lui.
  * **Le reflet ne tourne jamais** : c'est l'éclairage en espace monde (haut-gauche, 45°) ; blanc = éclat, noir = ombre, alpha = force, mélange normal. Pas de masque nécessaire (la couronne n'a pas de creux ; `masque: null` dans `potard.json`).
  * Ne **pas** recolorer les trois calques utilisés, ne pas ajouter d'ombre ou de lueur contraire. JUCE travaille en ARGB prémultiplié : charger via `ImageCache::getFromMemory` (ne pas prémultiplier une seconde fois).
  * Le **filmstrip** fourni par Knobsmith (128 images de 128 px, 256 px en @2x) n'est pas utilisé : à 100 % (s = 0,5) le potard fait 170 px à l'écran, au-delà de 128. La rotation directe des calques est la méthode retenue (c'est aussi l'« intégration directe » prévue par les règles).
  * **Rond repère** : cercle annulaire dessiné en code, même géométrie que le calque d'origine (distance au centre `0,6825·R`, rayon extérieur `0,0693·R`, rayon du trou `0,0333·R`, soit 116,03 / 11,77 / 5,65 pour R = 170 et 58,01 / 5,89 / 2,83 pour TRIM), qui tourne avec le potard et se dessine après le reflet. **Sa couleur est celle de la jauge en face de lui** = `gaugeRamp (f)` avec `f = valeur01` (AIR) ou `|dB|/12` (TRIM) : `airIndicatorColour` / `trimIndicatorColour`. Les règles Knobsmith interdisaient de recolorer le calque dans le code : remplacer le sprite par un rond vectoriel est un choix validé par la direction artistique.
* L'ombre de contact (occlusion) autour de chaque potard est dans le chassis ; le corps bitmap se pose par-dessus sans la recouvrir.

Interaction : conserver les composants `Knob` actuels (glisser, molette, double-clic, menus). Ne remplacer que leur `paint()` par `drawKnob` (pile) puis `drawAirGauge / drawTrimGauge` (jauge). Ordre : pile **puis** jauge (la jauge passe sur l'anneau métal, rayon 144,5).

### 5 bis. Dégradé des jauges : pourquoi il est calculé en code

Les dégradés d'Illustrator (`Breath_Grad_v004.svg`) sont **horizontaux** et couvrent tout le cercle de la jauge (x de −150,5 à +150,5 autour du centre) alors que l'arc ne va que de 7 h 30 à 4 h 30. Mesuré sur le mockup tel quel : à 0 % le bout vaut (1,121,178) au lieu de 026C9B, à 100 % (0,169,247) au lieu de 00B1FF, AIR est plus sombre à 25 % qu'à 0 % ; TRIM est plus clair à ±6 dB qu'à ±12 dB.
Le dégradé est donc **calculé le long de la courbe** (§5). Vérifié sur le rendu (couleur au bout de l'arc / sur le rond repère) :

| MID/HIGH AIR | 0 % | 25 % | 50 % | 75 % | 100 % |
|---|---|---|---|---|---|
| jauge = repère | **026C9B** (2,108,155) | (1,129,192) | **0095E5** (0,149,229) | (0,163,242) | **00B1FF** (0,177,255) |

| TRIM | −12 dB | −6 dB | 0 dB | +6 dB | +12 dB |
|---|---|---|---|---|---|
| jauge = repère | **00B1FF** | **0095E5** | **026C9B** | **0095E5** | **00B1FF** |

La couleur augmente de façon monotone avec la valeur (ou avec l'écart au neutre pour TRIM). Voir `reference/gradient_coherence.png`. Les couleurs de base sont celles de `Couleurs.txt` ; E5252A reste réservé à la fin des VU.

## 6. VU

* Barres : L x=1936,5 ; R x=2197 ; largeur 34 ; de y=304 à 1076 ; coins arrondis 5,85. Fentes (creux, dans le chassis) : x=1934,5 / 2195, y=302, 38×776.
* **Source** : RMS par canal comme la barre actuelle : `dB = 10·log10(outMs[ch])`.
* **dB → y** : interpolation linéaire par morceaux entre les graduations imprimées : `0→305 · −6→424,98 · −12→538,07 · −18→641,47 · −24→736,83 · −36→900,3 · −48→1019,88 · −60→1075` ; au-dessus de 0 dB → 304 ; sous −60 dB → rien. (La formule actuelle `((dB+60)/60)^1.6` reste à moins de 3,5 px de ces points mais n'est pas alignée sur les traits.)
* **Dessin** : clip = rectangle arrondi de la barre, puis clip = `y ≥ niveauY` (c'est le « masque blanc » du mockup), remplir avec le dégradé vertical *fixe* (y 1076 → 304), puis dessiner `vu_slot_overlay` dans le même clip.
* **Dégradé** (ancré sur la barre complète, donc le rouge n'apparaît qu'en touchant 0 dB) : `026C9B 0 · 0095E5 0,5 · 00B1FF 0,85 · 01AFFD 0,91 · 08ABF6 0,93 · 14A4EB 0,94 · 259ADC 0,95 · 3B8CC7 0,96 · 567CAE 0,97 · 776890 0,98 · 9C516D 0,99 · C53846 1 · E5252A 1`.
* Valeur d'exemple du mockup : L ≈ −17,2 dB (y=629) ; R ≈ −18,6 dB (y=651,16).
* **Non couverts par le mockup** : trait de crête, maintien, zone ambre, halo derrière la barre de l'éditeur actuel. Décision requise (§11).

## 7. LED CLIP

Centre (2083,75 ; 382). L'ouverture fait Ø 30 (rayon 15) ; la découpe (anneau noir 3 px) et un **disque noir r = 16,5** sont dans le chassis. Dessiner le bitmap à **31,2 px** (`led_off/on`), **clippé par un cercle de rayon 15** : le fond noir dessous évite tout liseré clair, le léger sur-dimensionnement évite tout jour. Aucun halo pour l'instant. État : `processor.clipped` → `led_on`, sinon `led_off`.

## 8. Boutons

| Bouton | Paramètre | Centre | Zone de clic (îlot) | Icône |
|---|---|---|---|---|
| POWER | `power` (bool, défaut ON) | (2205 ; 90) | x 2135, y 52,5, 140×75, r 37,5 | `icon_power.svg` |
| LINK | `link` (bool, défaut OFF) | (926,25 ; 1368) | x 856,25, y 1330,5, 140×75, r 37,5 | `icon_link.svg` |
| 2X | `quality` (choix 1x/2x/4x) | (2083,75 ; 1603,13) | x 2013,75, y 1565,63, 140×75, r 37,5 | `icon_oversampling.svg` ou texte |

* Couleurs : **inactif `6C6E70`**, **actif `0095E5`** (un seul gris, un seul bleu — y compris l'icône LINK et ses tirets, qui sont dans le chassis).
* Les icônes SVG sont **déjà positionnées par rapport au centre du bouton** (dont le décalage de −2,5 px de l'icône power voulu au mockup) : les dessiner centrées sur le centre du bouton. Les remplir avec `Drawable::replaceColour (Colours::black, couleur)`.
* **Animation retenue : « Pression douce »** (variation n°1). `p ∈ [0,1]` piloté par un ressort : `v += (520·(cible−p) − 36·v)·dt ; p += v·dt` (dt borné à 1/30 s), cible = 1 pendant l'appui dans l'îlot, 0 sinon. Image = `clamp(p,0,1) × 8` → fondu entre les deux frames voisines. L'icône suit le recul (`scale = 1 − 0,015·p`). Couleur de l'icône = mélange gris/bleu avec rattrapage `c += (état − c)·14·dt`.
* Bascule **au relâchement dans l'îlot uniquement** (la démo web basculait aussi en sortant ; la règle JUCE est le comportement standard).
* Les frames (`button_frames`) contiennent bevel rond, ombre et reculs ; fond **transparent** : elles se posent aussi bien sur `F1F1F2` (POWER, en-tête) que sur `F8F8F8`. Frame 0 = bouton au repos du rendu de référence.
* **2X — à décider** : le paramètre `quality` a 3 valeurs (1x/2x/4x, défaut 2x) ; le mockup montre « 2X » grisé. Trois options : (A) bascule 1x ↔ 2x, 4x réservé au menu ; (B) le bouton cycle 1X → 2X → 4X (libellé dynamique, centré sur l'encre, 30 px Poppins Medium, tracking 0,9 px) ; (C) simple indicateur non cliquable. `SkinButton` fournit A ; B se fait en dessinant `drawInkCentredBoth` au lieu de l'icône.

## 9. Textes dynamiques et polices

Tous : **Poppins Medium** (déjà chargée : `fonts.med`), 30 px (corps/em), alignement **centré sur l'encre**, ligne de base fixe.

| Id | Contenu du mockup | Couleur | Tracking | Centre X | Ligne de base Y |
|---|---|---|---|---|---|
| midAirValue | `50%` | 0095E5 | +0,03 em = 0,9 px | 572,5 | 1642 |
| highAirValue | `50%` | 0095E5 | 0,9 px | 1280 | 1642 |
| trimValue | `0 dB` | 0095E5 | 0,9 px | 2083,75 | 1457 |
| peakValue | `0.9%` | E5252A | 0 | 2083,75 | 511,85 |
| rmsValue | `-17.8` | E5252A | 0 | 2083,75 | 623,54 |

* **Corps** : `Font::withPointHeight (30)` donne l'em de 30 px. Attention : le code actuel utilise `FontOptions::withHeight (h)`, qui est ascent+descent (≈ 1,4×) : **ne pas réutiliser `fnt()`** tel quel. Contrôle : la hauteur d'encre des chiffres de « 0 dB » doit mesurer ≈ 22,5 design px (largeur d'encre ≈ 65,7 px).
* **Tracking** : `GlyphArrangement` + `moveRangeOfGlyphs` (px) — cf. `drawInkCentredText`. Le crénage natif de la police est conservé.
* **Centrage sur l'encre** : bornes du `Path` des glyphes (`ga.createPath`), pas `Justification::centred` (qui centre la boîte d'avance et décale jusqu'à ~3 px à cause du tracking).
* Formats : le mockup affiche « 50% » (l'éditeur actuel : « 50 % »), « 0 dB » (valeur signée à définir, ex. « +1.5 dB »), « 0.9% » pour PEAK alors que le mètre actuel est en dB → **à trancher** (§11).
* Les libellés fixes (MID AIR, HIGH AIR, TRIM, LINK, SAMPLE, PEAK, RMS, CLIP, L, R, dBFS, AIR, OUTPUT, « PRESENCE - 3/9 kHz », « AIR - 9 kHz + ») et les graduations VU sont **dans le chassis**. S'ils doivent devenir dynamiques (traduction, valeurs de bande), demander une variante de chassis sans eux.

## 10. Branchement sur l'existant

Paramètres (APVTS, `PluginProcessor.cpp`) → éléments :

| ID | Type | Élément UI |
|---|---|---|
| `power` | bool, défaut true | bouton POWER |
| `midAir`, `highAir` | float 0–100 (pas 0,1), défaut 0 | potards + valeurs `%` |
| `link` | bool, défaut false | bouton LINK (couple les deux potards) |
| `trim` | float −12…+12 dB, défaut 0 | potard TRIM, `trimValue` |
| `quality` | choix 1x/2x/4x, défaut 1 (2x) | bouton 2X (§8) |
| `stereoLink` | bool, défaut true | pas de contrôle dans le mockup (reste dans le menu) |
| `outMs[2]`, `outPeak[2]` | atomics (carré moyen / crête) | VU RMS ; PEAK / RMS (valeurs) |
| `clipped` | atomic bool | LED CLIP |

Étapes :
1. Ajouter à `juce_add_binary_data (BreathAssets …)` (CMakeLists.txt, ligne 18) : `assets/chassis_1x.png assets/chassis_2x.png assets/knob_big_1x.png assets/knob_big_2x.png assets/knob_trim_1x.png assets/knob_trim_2x.png assets/button_frames_1x.png assets/button_frames_2x.png assets/vu_slot_overlay_1x.png assets/vu_slot_overlay_2x.png assets/led_off_1x.png assets/led_off_2x.png assets/led_on_1x.png assets/led_on_2x.png assets/icon_power.svg assets/icon_link.svg assets/icon_oversampling.svg`. Identifiants générés : `chassis_1x_png`, `knob_big_2x_couronne_png`, `icon_power_svg`… (les polices existent déjà : `PoppinsMedium_ttf`, …).
2. Copier `source/BreathSkin.h` et `BreathSkinView.h` à côté de `PluginEditor.*`.
3. Remplacer les constantes de taille (§2) ; `resized()` : `skinView.setBounds (getLocalBounds())`.
4. Instancier `SkinView` + 3 `SkinButton` (cadres `button_frames_2x`, `setFrameScale (2)`, icônes via `Drawable::createFromImageData (BinaryData::icon_power_svg, …)`), brancher `onToggle` sur `ParameterAttachment` / `apvts`.
5. Dans le `timerCallback` de l'éditeur (30–60 Hz) : remplir `SkinView::State` (valeurs normalisées des paramètres, `10·log10(outMs[ch])`, `clipped`, textes) et appeler `setState`.
6. Conserver `Knob` (interaction) en supprimant son dessin ; conserver `Screen`, `BreathMenu`, presets, notice.
7. Retirer l'ancien fond procédural, `Meter::paint`, le texte « OVERSAMPLING 2X ».

## 11. Points à confirmer / décisions prises

1. Bouton **2X** : option A, B ou C (§8).
3. **PEAK** : « 0.9% » au mockup vs dB dans le mètre actuel ; formats de « 50% » / « 0 dB » (signe, décimales, espace avant %).
4. Couleur des valeurs PEAK/RMS : toujours `E5252A` (mockup) ou rouge seulement en écrêtage ?
5. VU : trait de crête, maintien, zone ambre de l'éditeur actuel — conservés (à dessiner) ou supprimés ?
6. Rond repère des potards : vectoriel, même couleur que la jauge en face (§5) ; seule entorse aux règles Knobsmith (validée côté direction artistique).
7. Réglage **Glow** (25/50/75/100 %) et halo de la LED allumée : hors mockup, à spécifier avec les « conditions particulières ».
8. Écran principal : reflet de verre par-dessus le contenu animé (export séparé si besoin) ; écran Presets : maquette de contenu à venir.
9. Dégradé des jauges calculé le long de la courbe (§5 bis) : les dégradés Illustrator du mockup ne sont plus utilisés.
10. Taille de fenêtre : la valeur par défaut (60 % = 705×540) et la mémorisation `uiSizeIdx` supposent de garder les mêmes hauteurs.

## 12. Recette (à faire dans JUCE)

* Superposer la capture de l'éditeur à 100 % (1175×900) sur `reference/Breath_Render_v035.png` réduit de moitié : tolérance 1 px sur les bords, textes à ±1 px.
* Contrôler à 60/75/100/150 % et en 1×/2× d'écran : pas de liseré clair autour de la LED ni des boutons ; bouts de jauge ronds ; pas de couture sur l'arc.
* Règles Knobsmith : rendu à 0°, 37° et 90° sur fond clair ET sombre — aucun arc de lumière flottant, éclats toujours en haut à gauche, repère exactement à 12 h à 0°, pivot au centre exact (`third_party/Knobsmith/verification_0_37_90.png`).
* États : potards à 0, 25, 50, 100 % et TRIM −12/0/+12 (voir `reference/states_check.png`), VU à −60/−18/0 dB, LED on/off, boutons au repos/enfoncés/basculés.
* Vérifier la hauteur d'encre des chiffres (≈ 22,5 px) pour valider `withPointHeight`.
