# BREATH (NINE HANDS | DSP) - notice PDF en français, illustrée avec le rendu réel du plugin (tools/render).
# Usage : python3 tools/manual.py <dossier des captures (sortie de tools/render)> <fichier PDF de sortie>
import os, sys, re, subprocess
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from reportlab.lib.pagesizes import A4
from reportlab.lib.units import mm
from reportlab.lib import colors
from reportlab.lib.styles import ParagraphStyle
from reportlab.platypus import (BaseDocTemplate, PageTemplate, NextPageTemplate, Frame, Paragraph, Spacer, Image as RLImage,
                                Table, TableStyle, PageBreak, KeepTogether, CondPageBreak)
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHOTS = sys.argv[1]
OUT = sys.argv[2]
VERSION = re.search(r"project\(Breath VERSION ([0-9.]+)\)", open(os.path.join(ROOT, "CMakeLists.txt")).read()).group(1)
TMP = os.path.join(os.path.dirname(os.path.abspath(OUT)), "notice_tmp")
os.makedirs(TMP, exist_ok=True)

FONTS = os.path.join(ROOT, "fonts"); FONTS2 = os.path.join(ROOT, "tools", "fonts_notice")
for n, f, d in (("Pop", "Poppins-Regular", FONTS), ("PopL", "Poppins-Light", FONTS2), ("PopM", "Poppins-Medium", FONTS), ("PopB", "Poppins-Bold", FONTS),
                ("Title", "BarlowCondensed-ExtraBold", FONTS2)):
    pdfmetrics.registerFont(TTFont(n, os.path.join(d, f + ".ttf")))

ACC = colors.HexColor("#0095E5"); ACC_L = colors.HexColor("#00B1FF")        # bleu de Breath (design v6)
DARK = colors.HexColor("#1A1C22"); GREY = colors.HexColor("#646B76"); LIGHT = colors.HexColor("#E8F3FC")
LOGO_PNG = os.path.join(TMP, "nine_hands_logo_blanc.png")
subprocess.run(["rsvg-convert", "-w", "1200", os.path.join(ROOT, "tools", "fonts_notice", "NineHandsLogoWhite.svg"), "-o", LOGO_PNG], check=True)

def shot(name): return Image.open(os.path.join(SHOTS, name)).convert("RGB")
src = shot("breath_overview.png")
k = src.width / 2350.0                                 # repère du design : 2350 x 1800 px

# ---------- capture annotée ----------
marks = [(1, 985, 90), (2, 2205, 170), (3, 925, 300), (4, 440, 320), (5, 1500, 320), (6, 340, 760), (7, 480, 860),
         (8, 330, 1210), (9, 926, 1250), (10, 1480, 1210), (11, 1840, 240), (12, 2083, 260), (13, 1960, 1180), (14, 1940, 1520)]
ann = src.copy(); dr = ImageDraw.Draw(ann)
fnt = ImageFont.truetype(os.path.join(FONTS, "Poppins-Bold.ttf"), 26)
for n, x, y in marks:
    cx, cy, r = x * k, y * k, 21
    dr.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(255, 255, 255), outline=(0, 149, 229), width=4)
    dr.text((cx, cy + 1), str(n), font=fnt, fill=(20, 80, 130), anchor="mm")
annotated = os.path.join(TMP, "annotated.png"); ann.save(annotated)

def crop_u(im, box): return im.crop(tuple(int(v * k) for v in box))
bars = os.path.join(TMP, "bars.png")
a = crop_u(src, (1020, 45, 1826, 136)); b = crop_u(shot("breath_status.png"), (1020, 45, 1826, 136))
st_img = Image.new("RGB", (a.width, a.height * 2 + 12), (255, 255, 255)); st_img.paste(a, (0, 0)); st_img.paste(b, (0, a.height + 12)); st_img.save(bars)
screen = os.path.join(TMP, "screen.png"); crop_u(src, (66, 230, 1786, 1150)).save(screen)
knobs = os.path.join(TMP, "knobs.png"); crop_u(shot("breath_link.png"), (370, 1160, 1490, 1620)).save(knobs)
meters = os.path.join(TMP, "meters.png"); crop_u(src, (1840, 170, 2340, 1660)).save(meters)

# ---------- couverture : fenêtre détourée (coins arrondis) sur fond noir, reflet au sol, halo bleu très doux ----------
cutw, cuth = src.size
rmask = Image.new("L", src.size, 0); ImageDraw.Draw(rmask).rounded_rectangle((0, 0, cutw - 1, cuth - 1), radius=int(30 * k), fill=255)
cut = Image.new("RGBA", src.size, (0, 0, 0, 0)); cut.paste(src, (0, 0), rmask)
cw, ch = cut.size
pad = int(cw * 0.10)
canvas = Image.new("RGBA", (cw + 2 * pad, int(ch * 1.30) + pad), (0, 0, 0, 255))
yy, xx = np.mgrid[0:canvas.height, 0:canvas.width].astype(np.float64)
gcx, gcy = canvas.width / 2, pad + ch * 0.45
glow = np.exp(-(((xx - gcx) / (cw * 0.52)) ** 2 + ((yy - gcy) / (ch * 0.48)) ** 2)) * 34
edge = np.clip(np.minimum.reduce([xx, canvas.width - 1 - xx, yy, canvas.height - 1 - yy]) / (pad * 0.9), 0, 1)
glow *= edge ** 2
halo = np.dstack([glow * 0.18, glow * 0.61, glow * 0.91, np.full_like(glow, 255)]).astype(np.uint8)
canvas = Image.alpha_composite(canvas, Image.fromarray(halo, "RGBA"))
refl = cut.transpose(Image.FLIP_TOP_BOTTOM)
ra = np.array(refl).astype(np.float64)
fade = np.clip(1 - np.arange(refl.height) / (refl.height * 0.22), 0, 1) ** 1.6 * 0.22
ra[..., 3] *= fade[:, None]
canvas.alpha_composite(Image.fromarray(ra.astype(np.uint8), "RGBA"), (pad, pad + ch + 6))
canvas.alpha_composite(cut, (pad, pad))
canvas = canvas.crop((0, 0, canvas.width, pad + int(ch * 1.20)))
cover = os.path.join(TMP, "cover_cutout.png"); canvas.convert("RGB").save(cover)
COVER_PAD, COVER_CW, COVER_CH = pad, cw, ch

def img(path, width):
    im = Image.open(path); h = width * im.height / im.width
    return RLImage(path, width=width, height=h)

# ---------- styles ----------
st = {
    "h1": ParagraphStyle("h1", fontName="PopB", fontSize=20, leading=24, textColor=ACC, spaceAfter=8, spaceBefore=4, keepWithNext=1),
    "h2": ParagraphStyle("h2", fontName="PopM", fontSize=13, leading=17, textColor=DARK, spaceAfter=4, spaceBefore=10, keepWithNext=1),
    "p": ParagraphStyle("p", fontName="Pop", fontSize=9.6, leading=14, textColor=DARK, spaceAfter=5),
    "small": ParagraphStyle("small", fontName="Pop", fontSize=8.2, leading=11.5, textColor=GREY, spaceAfter=6),
    "cell": ParagraphStyle("cell", fontName="Pop", fontSize=8.4, leading=11, textColor=DARK),
    "cellb": ParagraphStyle("cellb", fontName="PopM", fontSize=8.4, leading=11, textColor=DARK),
}
def P(t, s="p"): return Paragraph(t, st[s])
def bullets(items): return [P("&bull;&nbsp;&nbsp;" + i) for i in items]
def table(rows, widths, header=True):
    data = [[P(c, "cellb" if (header and r == 0) else "cell") for c in row] for r, row in enumerate(rows)]
    t = Table(data, colWidths=widths, repeatRows=1 if header else 0)
    style = [("VALIGN", (0, 0), (-1, -1), "TOP"), ("LINEBELOW", (0, 0), (-1, -1), 0.3, colors.HexColor("#D6E2EC")),
             ("TOPPADDING", (0, 0), (-1, -1), 3), ("BOTTOMPADDING", (0, 0), (-1, -1), 3)]
    if header: style += [("BACKGROUND", (0, 0), (-1, 0), LIGHT), ("LINEBELOW", (0, 0), (-1, 0), 0.8, ACC)]
    t.setStyle(TableStyle(style)); return t

W = A4[0] - 36 * mm
f = [NextPageTemplate("p"), Spacer(1, 1), PageBreak()]

W = A4[0] - 36 * mm
f = [NextPageTemplate("p"), Spacer(1, 1), PageBreak()]

# ---------- 1. Présentation ----------
f.append(P("1. Présentation", "h1"))
f += [P("<b>Breath</b> ajoute de la brillance, de la présence et de l'« air » à une voix, un instrument ou un mix entier, <b>sans rendre le son agressif</b>. Deux réglages suffisent : <b>MID AIR</b> pour la présence, <b>HIGH AIR</b> pour l'air."),
      P("Il s'inspire du plugin gratuit <b>Fresh Air</b> de Slate Digital, lui-même inspiré des « exciters » à base de <b>Dolby A</b> modifiés des studios : on n'y utilise que l'encodeur, sans décodage, sur les bandes aiguës. Breath reprend ce principe avec son propre moteur :")]
f += bullets(["<b>Les détails faibles sont remontés fortement</b> (souffle, consonnes légères, queues de reverb, attaques douces) : jusqu'à +10 dB en MID AIR et +12 dB en HIGH AIR, réglage à 100 %.",
              "<b>Les aigus forts le sont très peu</b> (sifflantes, cymbales, attaques dures) : environ +2 dB. C'est ce qui donne de l'air sans dureté ni sifflement.",
              "<b>Une part « exciter »</b> : un écrêteur doux sur la voie ajoutée produit des harmoniques fines sur les attaques.",
              "<b>Une petite part fixe</b> (cloche large à 5 kHz, plateau à 12 kHz) garde un peu d'air sur les passages forts."])
f.append(P("À 0 %, Breath est parfaitement neutre (0,000 dB mesuré). Les bandes sont séparées par des filtres Linkwitz-Riley qui restent en phase : l'air s'ajoute sans creux aux fréquences de coupure."))

# ---------- 2. Installation ----------
f.append(P("2. Installation", "h1"))
f.append(P("Windows", "h2"))
f.append(P("Téléchargez <b>Breath-VST3-Windows.zip</b>, décompressez-le et copiez le dossier <b>Breath.vst3</b> dans <b>C:\\Program Files\\Common Files\\VST3</b>. Breath est aussi disponible dans l'application <b>Backline</b>, qui l'installe et le met à jour."))
f.append(P("macOS", "h2"))
f.append(P("Téléchargez <b>Breath-VST3-macOS.zip</b>, décompressez-le et copiez <b>Breath.vst3</b> dans <b>~/Library/Audio/Plug-Ins/VST3</b> (binaire universel Apple Silicon et Intel). Le plugin est signé ad hoc : au premier lancement, autorisez-le si besoin dans Réglages Système &gt; Confidentialité et sécurité."))
f.append(P("Dans Reaper", "h2"))
f.append(P("Options &gt; Preferences &gt; Plug-ins &gt; VST : <b>Re-scan</b>. Breath apparaît sous le nom <b>Breath (NINE HANDS | DSP)</b>. Il accepte une piste mono ou stéréo et annonce sa latence au DAW, qui la compense (4 échantillons en 2x)."))
f.append(PageBreak())

# ---------- 3. Vue d'ensemble ----------
f.append(P("3. Vue d'ensemble", "h1"))
f.append(img(annotated, W)); f.append(Spacer(1, 3 * mm))
ov = [["N°", "Élément", "Rôle"],
      ["1", "Barre de presets", "Flèches : preset précédent / suivant ; clic sur le nom : liste des presets. Devient la ligne d'état pendant un réglage (section 8)."],
      ["2", "POWER", "Allume ou contourne Breath, en fondu, sans décalage. Clic droit : MIDI Learn."],
      ["3", "Écran « air »", "Ce que fait Breath en direct (section 5)."],
      ["4", "MID AIR ADDED", "Air ajouté en ce moment dans la bande de présence."],
      ["5", "HIGH AIR ADDED", "Air ajouté en ce moment au-dessus de 9 kHz."],
      ["6", "Arc des aigus", "Niveau des aigus (au-dessus de 3 kHz) avec sa comète lumineuse."],
      ["7", "Arcs intérieurs", "Air ajouté par MID (bleu) et HIGH (bleu clair), de 0 à +12 dB."],
      ["8", "MID AIR", "Quantité de présence, 0 à 100 % (section 4)."],
      ["9", "LINK", "Fait bouger MID AIR et HIGH AIR ensemble (section 4). Clic droit : MIDI Learn."],
      ["10", "HIGH AIR", "Quantité d'air, 0 à 100 % (section 4)."],
      ["11", "OUTPUT", "Vumètre de sortie RMS, gauche et droite (section 6)."],
      ["12", "CLIP, PEAK, RMS", "Témoin d'écrêtage, crête maximale et niveau RMS en chiffres (section 6)."],
      ["13", "TRIM", "Volume de sortie, −12 à +12 dB."],
      ["14", "2X / SAMPLE", "Suréchantillonnage : chaque clic passe à 1X, 2X puis 4X."]]
f.append(table(ov, [10 * mm, 34 * mm, W - 44 * mm]))

# ---------- 4. Réglages ----------
f.append(P("4. Les réglages", "h1"))
f.append(img(knobs, W * 0.62))
f.append(P("MID AIR : la présence", "h2"))
f.append(P("Agit sur la bande <b>3 - 9 kHz</b> : intelligibilité d'une voix, mordant d'une guitare, claquement d'une caisse claire. De 0 à 100 % ; à 100 %, les détails faibles de cette bande gagnent jusqu'à +10 dB, les passages forts environ +2 dB. Le rond repère du potard et la jauge bleue indiquent la position ; leur bleu s'éclaircit à mesure que le réglage monte."))
f.append(P("HIGH AIR : l'air", "h2"))
f.append(P("Agit <b>au-dessus de 9 kHz</b> : souffle, ouverture, brillance d'un mix. De 0 à 100 % ; à 100 %, les détails faibles gagnent jusqu'à +12 dB, les aigus forts environ +2 dB."))
f.append(P("Pourquoi le résultat dépend du niveau", "h2"))
f.append(P("Comme l'original, Breath réagit au <b>niveau réel</b> des aigus : plus une piste est calme dans l'aigu, plus elle reçoit d'air. Sur un mix déjà très brillant, l'effet reste discret ; sur une prise terne, il est net. Les mesures sur de la musique donnent, à 100 %, environ +3,9 dB dans la bande de présence et +3,5 dB au-dessus de 9 kHz (MID et HIGH réglés seuls)."))
f.append(table([["Niveau des aigus", "−60 dBFS", "−40 dBFS", "−30 dBFS", "−20 dBFS", "−10 dBFS"],
                ["MID AIR 100 % (5 kHz)", "+10,3 dB", "+9,6 dB", "+6,9 dB", "+3,8 dB", "+2,3 dB"],
                ["HIGH AIR 100 % (12 kHz)", "+11,6 dB", "+8,3 dB", "+4,5 dB", "+2,4 dB", "+1,6 dB"],
                ["MID / HIGH 50 %", "+5,0 / +5,6 dB", "+5,0 / +5,2 dB", "", "+2,9 / +1,8 dB", ""]],
               [36 * mm] + [(W - 36 * mm) / 5] * 5))
f.append(P("LINK", "h2"))
f.append(P("Quand LINK est allumé (icône bleue du bouton entre les potards), tourner l'un des deux potards déplace l'autre <b>du même écart</b> : on garde l'équilibre présence / air en dosant la quantité globale. Fonctionne aussi avec l'automation et le MIDI. Clic droit sur LINK : MIDI Learn."))
f.append(P("TRIM", "h2"))
f.append(P("Volume de sortie, de −12 à +12 dB (jauge qui part de 12 h vers la gauche ou la droite), pour comparer à volume égal (Breath ajoute peu de niveau global : environ +0,1 dB à 100 % sur un mix). Double-clic : retour à 0 dB."))
f.append(P("Commandes à la souris", "h2"))
f += bullets(["Glisser vers le haut ou le bas ; avec Maj : réglage fin.", "Molette : petits pas ; double-clic : valeur par défaut.", "Clic droit sur un potard : MIDI Learn, Clear MIDI, Cancel MIDI learn."])

# ---------- 5. Écran ----------
f.append(PageBreak())
f.append(P("5. L'écran « air »", "h1"))
f.append(img(screen, W))
f += bullets(["<b>Arc de points</b> : niveau des aigus (au-dessus de 3 kHz) tel que le mesure Breath, de −72 à 0 dBFS, avec une comète lumineuse. Plus la comète est à gauche, plus Breath ajoute d'air ; vers la droite (aigus forts), il en ajoute peu.",
              "<b>Valeur centrale</b> : le même niveau en chiffres (HF LEVEL).",
              "<b>Arcs intérieurs</b> : air réellement ajouté par MID AIR (bleu) et HIGH AIR (bleu clair), de 0 à +12 dB ; valeurs chiffrées en haut à gauche et à droite.",
              "<b>Brume bleue</b> : elle « respire » doucement tant que Breath ajoute de l'air ; son intensité suit le réglage Glow."])

# ---------- 6. Vumètre ----------
f.append(P("6. Vumètre de sortie", "h1"))
f.append(Table([[img(meters, 34 * mm), [P("Mesure après Breath et le TRIM, gauche et droite :"),
      *bullets(["<b>Barres L / R</b> : niveau RMS (intégration d'environ 300 ms), du bleu sombre au bleu clair, rouge seulement en touchant 0 dBFS.",
                "<b>PEAK</b> : crête maximale en dBFS depuis la dernière remise à zéro ; <b>RMS</b> : niveau RMS actuel (le plus fort des deux canaux).",
                "<b>CLIP</b> : la LED s'allume en rouge 1,5 s après un dépassement de 0 dBFS ; son halo suit le réglage Glow.",
                "Un clic dans la zone OUTPUT remet PEAK et CLIP à zéro.",
                "<b>2X / SAMPLE</b> : suréchantillonnage, chaque clic passe à 1X, 2X puis 4X (2X par défaut ; latence 0, 4 ou 6 échantillons, compensée par le DAW)."])]]],
               colWidths=[40 * mm, W - 40 * mm], style=[("VALIGN", (0, 0), (-1, -1), "TOP")]))

# ---------- 7. Menu clic droit ----------
f.append(P("7. Menu clic droit", "h1"))
f.append(table([["Entrée", "Rôle"],
                ["Presets", "Presets d'usine, Save preset..., Load preset... (fichiers .breath dans Documents/Nine Hands DSP/Breath)."],
                ["Link Mid Air and High Air", "Même effet que le bouton LINK."],
                ["Stereo link", "Activé par défaut : les deux canaux réagissent ensemble, l'image stéréo ne bouge pas. Désactivé : chaque canal réagit seul."],
                ["Oversampling", "1x, 2x (par défaut) ou 4x, avec la latence de chacun (même réglage que le bouton 2X). 2x limite le repliement des harmoniques ajoutées ; 4x n'apporte presque rien de plus."],
                ["MIDI", "Cancel MIDI learn, Clear all MIDI. L'apprentissage se fait par clic droit sur un potard ou un bouton."],
                ["Plugin size", "60 % (par défaut), 75 %, 100 % ; Default size : taille d'ouverture des nouvelles fenêtres."],
                ["Glow intensity", "Intensité des lumières (écran, halo de la LED CLIP) : 25, 50, 75 ou 100 %."]],
               [42 * mm, W - 42 * mm]))

# ---------- 8. MIDI, fenêtre, ligne d'état ----------
f.append(P("8. MIDI, fenêtre et ligne d'état", "h1"))
f.append(P("MIDI Learn", "h2"))
f.append(P("Aucun CC n'est assigné par défaut. Clic droit sur MID AIR, HIGH AIR, TRIM, LINK ou POWER, puis <b>MIDI Learn</b> : le premier CC reçu est assigné. La course de la pédale d'expression est apprise automatiquement (0 et 100 % exacts même si elle n'envoie pas 0 ou 127). Les assignations sont enregistrées avec le projet."))
f.append(P("Fenêtre", "h2"))
f.append(P("Elle s'ouvre à 60 % (705 × 540), ne descend jamais en dessous, et s'agrandit jusqu'à 150 % par le coin, proportions fixes."))
f.append(KeepTogether([P("Ligne d'état", "h2"), Table([[img(bars, 80 * mm), P("Au repos, la barre affiche le preset (avec une étoile s'il a été modifié). Dès qu'un réglage bouge (souris, automation, MIDI), elle affiche sa valeur, puis la barre de presets revient après 2,5 s. Un clic pendant l'affichage de la ligne d'état fait revenir les presets.")]],
               colWidths=[84 * mm, W - 84 * mm], style=[("VALIGN", (0, 0), (-1, -1), "MIDDLE")])]))

# ---------- 9. Presets ----------
f.append(P("9. Presets d'usine", "h1"))
f.append(table([["Preset", "Réglages"],
                ["Default", "Tout à 0 : Breath neutre."],
                ["Lead Vocal Presence", "MID 45 %, HIGH 30 %, TRIM −1 dB : voix plus intelligible, devant le mix."],
                ["Lead Vocal Air", "MID 25 %, HIGH 60 %, TRIM −1 dB : voix aérée, souffle et brillance."],
                ["Backing Vocals Shine", "MID 20 %, HIGH 70 %, TRIM −1,5 dB : chœurs qui brillent derrière la voix principale."],
                ["Rap Vocal Upfront", "MID 60 %, HIGH 35 %, TRIM −1,5 dB : diction en avant."],
                ["Acoustic Guitar Sparkle", "MID 30 %, HIGH 50 %, TRIM −1 dB : cordes et attaque du médiator."],
                ["Distorted Guitars Bite", "MID 35 %, HIGH 15 %, TRIM −0,5 dB : mordant sans fizz."],
                ["Drum Overheads", "MID 15 %, HIGH 55 %, TRIM −1 dB : cymbales ouvertes sans dureté."],
                ["Snare Snap", "MID 50 %, HIGH 25 %, TRIM −1 dB : claquement de la caisse claire."],
                ["Piano &amp; Keys Clarity", "MID 35 %, HIGH 30 %, TRIM −1 dB."],
                ["Mix Bus Air", "MID 15 %, HIGH 30 %, LINK, TRIM −0,5 dB : bus de mixage."],
                ["Master Sheen", "MID 10 %, HIGH 20 %, LINK, TRIM −0,3 dB : touche finale au mastering."],
                ["Dull Recording Rescue", "MID 55 %, HIGH 65 %, TRIM −2 dB : prise terne."],
                ["Full Fresh", "MID 100 %, HIGH 100 %, LINK, TRIM −3 dB : effet maximal."]],
               [44 * mm, W - 44 * mm]))
f.append(P("Les presets ne changent ni Power, ni le suréchantillonnage, ni la liaison stéréo.", "small"))

# ---------- 10. Conseils ----------
f.append(P("10. Conseils d'utilisation", "h1"))
f += bullets(["Sur une voix, placez Breath <b>après</b> la compression et le de-esser : il réagit alors à un niveau stable et n'accentue pas les sifflantes.",
              "Dosez à l'oreille en comparant avec <b>Power</b> ; si le volume global monte un peu, compensez avec <b>TRIM</b> pour juger à volume égal.",
              "Sur un bus ou un master, restez bas (10 à 30 %) avec <b>LINK</b> : quelques pour cent suffisent à ouvrir un mix.",
              "Sur des guitares saturées (7 ou 8 cordes), préférez MID AIR à HIGH AIR : le mordant vient de la présence, l'extrême aigu ajoute surtout du souffle d'ampli.",
              "Regardez l'écran : si la comète reste à droite (aigus déjà forts), Breath travaillera peu ; c'est normal et voulu."])

# ---------- 11. Caractéristiques ----------
f.append(KeepTogether([P("11. Caractéristiques techniques", "h1"), table([
    ["Format", "VST3 (Windows 64 bits, macOS universel), mono ou stéréo"],
    ["Moteur", "3 bandes Linkwitz-Riley 24 dB/oct (3 kHz, 9 kHz) en phase ; voie latérale par bande façon encodeur Dolby A : détecteur crête à deux relâchements (rapide 45 / 30 ms, lent 420 / 300 ms), gain bas niveau jusqu'à +10 / +12 dB, sortie plafonnée en douceur (−30 / −36 dBFS), écrêteur doux ; part fixe : cloche +1,5 dB à 5 kHz, plateau +2,5 dB à 12 kHz (à 100 %)"],
    ["Liaison stéréo", "détecteurs liés par défaut (désactivable)"],
    ["Suréchantillonnage", "1x, 2x (par défaut), 4x ; filtres demi-bande IIR ; latence 0, 4 ou 6 échantillons"],
    ["Harmoniques", "−53 à −46 dB sous la fondamentale (sinus à −6 dBFS, HIGH AIR 100 %)"],
    ["Neutralité", "0,000 dB à 0 % ; transitions de réglage lissées (20 ms)"],
    ["Charge processeur", "environ 1 % d'un cœur en 1x, 2 % en 2x, 4 % en 4x (48 kHz, mesure indicative)"],
    ["MIDI", "MIDI Learn sur tous les réglages, aucun CC par défaut"],
    ["Fenêtre", "60 / 75 / 100 %, jusqu'à 150 %, jamais sous 60 % ; anti-gel v2 sous Windows"]],
    [30 * mm, W - 30 * mm], header=False)]))

def deco(c, doc):
    c.saveState()
    c.setFillColor(DARK); c.rect(0, A4[1] - 6 * mm, A4[0], 6 * mm, stroke=0, fill=1)
    c.setFillColor(ACC); c.rect(0, A4[1] - 6.8 * mm, A4[0], 0.8 * mm, stroke=0, fill=1)
    c.setFont("Pop", 7.5); c.setFillColor(GREY)
    c.drawString(18 * mm, 10 * mm, "Breath (NINE HANDS | DSP) · v" + VERSION)
    c.drawRightString(A4[0] - 18 * mm, 10 * mm, str(doc.page))
    c.restoreState()

# ---- Couverture « minimale » (modèle 6) : gabarit fixe commun à toutes les notices ----
COVER_NAME = "BREATH"; COVER_SUB = "Aigus dynamiques"
PEDAL_H, PEDAL_MAXW, PEDAL_TOP = 82 * mm, 115 * mm, 84 * mm
LANG_TOP = 18 * mm
NAME_TOP, NAME_PT = 194 * mm, 30
SUB_TOP, SUB_PT = 208 * mm, 10
LOGO_W, LOGO_BOTTOM = 38 * mm, 22 * mm
BAND_H = 3 * mm
def cover_bg(c, doc):
    c.saveState(); c.setFillColor(colors.black); c.rect(0, 0, A4[0], A4[1], stroke=0, fill=1)
    c.setFillColor(ACC); c.rect(0, 0, A4[0], BAND_H, stroke=0, fill=1)
    def line(text, top, font, size, cs, col):
        w = pdfmetrics.stringWidth(text, font, size) + cs * (len(text) - 1)
        t = c.beginText((A4[0] - w) / 2, A4[1] - top - size * 0.8); t.setFont(font, size); t.setCharSpace(cs)
        t.setFillColor(col); t.textOut(text); c.drawText(t)
    line("FRANÇAIS", LANG_TOP, "PopM", 8.5, 0, ACC_L)
    ci = Image.open(cover); iw, ih = ci.size
    kk = min(PEDAL_H / COVER_CH, PEDAL_MAXW / COVER_CW)
    dw, dh = iw * kk, ih * kk
    y0 = A4[1] - (PEDAL_TOP + (PEDAL_H - COVER_CH * kk) / 2) + COVER_PAD * kk
    c.drawImage(cover, (A4[0] - dw) / 2, y0 - dh, dw, dh)
    line(COVER_NAME, NAME_TOP - NAME_PT * 0.02, "Title", NAME_PT, NAME_PT * 0.5, colors.white)
    line(COVER_SUB, SUB_TOP, "Pop", SUB_PT, 1.5, colors.HexColor("#BDC4B8"))
    lw, lh = Image.open(LOGO_PNG).size
    c.drawImage(LOGO_PNG, (A4[0] - LOGO_W) / 2, LOGO_BOTTOM, LOGO_W, LOGO_W * lh / lw, mask="auto")
    c.restoreState()

doc = BaseDocTemplate(OUT, pagesize=A4, leftMargin=18 * mm, rightMargin=18 * mm, topMargin=16 * mm, bottomMargin=18 * mm,
                      title="BREATH - Notice v" + VERSION, author="NINE HANDS | DSP")
doc.addPageTemplates([PageTemplate(id="cover", frames=[Frame(doc.leftMargin, doc.bottomMargin, doc.width, doc.height, id="fc")], onPage=cover_bg),
                      PageTemplate(id="p", frames=[Frame(doc.leftMargin, doc.bottomMargin, doc.width, doc.height, id="f")], onPage=deco)])
doc.build(f)
print(OUT)
