#include "PluginEditor.h"
#include <BinaryData.h>

// La façade reprend la disposition du manuel (page 6). Les coordonnées ci-dessous sont celles
// du dessin du manuel, converties par at() vers celles de l'interface.
//
// Refaite en pixel art le 12 novembre 2026, dans le style retenu pour Huit :
//   - boutons, prises, leviers, touches, diodes, molettes, clavier et câbles sont dessinés pixel
//     par pixel dans le code, puis agrandis ×2 sans lissage (un pixel du dessin = 2 pixels de la
//     façade) ; les boutons tournent vraiment, leur jupe crantée aussi ;
//   - les teintes sont celles relevées sur photos (marque/teintes-grandmere.md) : des pastels,
//     un noir qui est un gris très foncé, des capuchons en aluminium, des molettes blanches ;
//   - toutes les inscriptions sont en Silkscreen (police pixel, licence SIL OFL 1.1) ;
//   - la règle de langue : ce qui est imprimé sur la machine reste en anglais ; ce que nous
//     ajoutons est en français, sur du scotch (SYNCHRO, les quatre réglages du bandeau, la
//     plaque de la collection).

PolicesGrandmere::PolicesGrandmere()
    : silkscreen (juce::Typeface::createSystemTypefaceFor (BinaryData::SilkscreenRegular_ttf,
                                                            (size_t) BinaryData::SilkscreenRegular_ttfSize))
{
}

void DessinGarde::dessiner (juce::Graphics& g, int w, int h, const std::function<void (juce::Graphics&)>& peindre)
{
    if (w <= 0 || h <= 0) return;
    // l'échelle physique comprend l'agrandissement de la fenêtre et celui de l'écran
    const float s = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (s <= 0.0f) return;
    if (image.isNull() || s != echelle || w != largeur || h != hauteur)
    {
        // rendu à l'échelle exacte, recopié à l'inverse exact : chaque pixel retombe à sa place,
        // même quand w × s ne tombe pas juste (842 × 1,25 = 1052,5)
        echelle = s; largeur = w; hauteur = h;
        image = juce::Image (juce::Image::ARGB, juce::jmax (1, (int) std::ceil ((float) w * s)),
                             juce::jmax (1, (int) std::ceil ((float) h * s)), true);   // type natif : Direct2D sous Windows
        juce::Graphics gi (image);
        gi.addTransform (juce::AffineTransform::scale (s));
        peindre (gi);
    }
    juce::Graphics::ScopedSaveState etat (g);
    g.setOpacity (1.0f);
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
    g.drawImageTransformed (image, juce::AffineTransform::scale (1.0f / s));
}

namespace
{
// ── Teintes (marque/teintes-grandmere.md) ──
const juce::Colour fond        { 0xff141211 };   // la caisse, autour des panneaux
const juce::Colour noir        { 0xff262220 };   // les panneaux noirs : un gris très foncé, un peu chaud
const juce::Colour bordCaisse  { 0xff3b3633 };
const juce::Colour filetModule { 0xff77716b };   // le filet clair autour des modules noirs
const juce::Colour jaune       { 0xffe9e27f };
const juce::Colour bleu        { 0xffb2cede };
const juce::Colour vert        { 0xffb2da8a };
const juce::Colour rouge       { 0xffd8473f };
const juce::Colour blanc       { 0xffece7df };   // inscriptions sur le noir
const juce::Colour blancPale   { 0xffb9b2a9 };   // graduations, petites inscriptions sur le noir
const juce::Colour ambre       { 0xffffb648 };   // touches enfoncées du clavier
const juce::Colour vertPlay    { 0xffc4e4a0 };
const juce::Colour bleuHold    { 0xffb2dee6 };
const juce::Colour jauneTap    { 0xfff0e4a0 };
const juce::Colour jupe        { 0xff1b1817 };   // jupe noire des boutons
const juce::Colour jupeCran    { 0xff2b2725 };
const juce::Colour jupeReflet  { 0xff433d3a };
const juce::Colour alu         { 0xffcfcac5 };   // capuchon en aluminium
const juce::Colour aluClair    { 0xffeeebe7 };
const juce::Colour aluSombre   { 0xff9a958f };
const juce::Colour trait       { 0xfff4f1ec };   // repère blanc des boutons
const juce::Colour toucheBlanche { 0xfff1e9e1 };
const juce::Colour toucheNoire   { 0xff1e1b1c };
const juce::Colour moletteBlanc  { 0xffe4ddd3 };
const juce::Colour encreScotch     { 0xff1f1d1a };

// Le nom affiché sur la façade : c'est le seul endroit où il apparaît
const char* const nomGrand = "GRAND";
const char* const nomMere = "MÈRE";

// ── Coordonnées ──
// Le dessin du manuel est mis à l'échelle de la façade (1400 pixels de large, contre 1204 avant
// le passage en pixels : les lettres de Silkscreen sont plus larges, il leur faut la place).
constexpr float S = 0.907f * 1400.0f / 1204.0f, X0 = 273.0f, Y0 = 138.0f;
juce::Point<float> at (float x, float y) { return { (x - X0) * S, (y - Y0) * S }; }
juce::Rectangle<float> box (float x0, float y0, float x1, float y1) { return { at (x0, y0), at (x1, y1) }; }

// ── Texte ──
// Toutes les inscriptions passent par ici : textScale les grossit d'un coup (retour d'écoute : 7 à
// 9 pt, c'est trop petit). Les tailles de base sont celles du dessin ; avec ×1,25 :
//   - titres des modules et noms des boutons (9) : 11,25 px de corps ;
//   - prises et positions des leviers (6,4) : 8 px, soit exactement un pixel de police par pixel
//     d'écran, le plus net possible là où la machine est la plus serrée.
constexpr float textScale = 1.25f;
constexpr float tTitre = 9.0f, tLibelle = 9.0f, tPetit = 6.4f, tRepere = 8.0f;

float corps (float taille) { return taille * textScale; }

juce::Font silkscreen (float corpsPx)
{
    juce::SharedResourcePointer<PolicesGrandmere> p;
    return juce::Font (juce::FontOptions (p->silkscreen).withPointHeight (corpsPx));
}

juce::Font police (float taille) { return silkscreen (corps (taille)); }

float largeurTexte (const juce::Font& f, const juce::String& t) { return juce::GlyphArrangement::getStringWidth (f, t); }

// Un pixel de la police, en pixels de la façade, pour une taille de base
float unite (float taille) { return corps (taille) / 8.0f; }

// Largeur d'un texte, en pixels de la façade
float largeur (const juce::String& t, float taille) { return largeurTexte (silkscreen (8.0f), t) * unite (taille); }

// ── Pixels ──
// Arrondi de Python (moitié vers le pair), comme le générateur de la maquette de Huit
int arrondi (double v) { return (int) std::nearbyint (v); }

juce::Image nouvelleImage (int w, int h)
{
    return juce::Image (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
}

void pose (juce::Image& im, int x, int y, juce::Colour c)
{
    if (x >= 0 && y >= 0 && x < im.getWidth() && y < im.getHeight()) im.setPixelAt (x, y, c);
}

// Un pixel du dessin = 2 pixels de la façade, agrandi sans lissage
constexpr float px = 2.0f;

void dessiner (juce::Graphics& g, const juce::Image& im, float x, float y, float echelle = px)
{
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
    g.drawImageTransformed (im, juce::AffineTransform::scale (echelle).translated (std::round (x), std::round (y)));
}

void dessinerCentre (juce::Graphics& g, const juce::Image& im, juce::Point<float> c, float echelle = px)
{
    dessiner (g, im, c.x - (float) im.getWidth() * echelle * 0.5f, c.y - (float) im.getHeight() * echelle * 0.5f, echelle);
}

// Bouton de la machine : jupe noire crantée (les crans tournent avec le bouton), capuchon en
// aluminium, repère blanc sur la jupe, 11 graduations. Angles en radians, 0 = 3 h, sens des
// aiguilles d'une montre. r = rayon de la jupe en pixels du dessin, ecart = distance des
// graduations à la jupe (0 : pas de graduations).
juce::Image imageBouton (double angle, int r, int ecart, juce::Colour graduation, double debut, double fin)
{
    const int n = 2 * (r + ecart) + 3, c = n / 2;
    auto im = nouvelleImage (n, n);
    if (ecart > 0)
        for (int i = 0; i < 11; ++i)
        {
            const double a = debut + (fin - debut) * i / 10.0, rr = r + ecart;
            pose (im, arrondi (c + std::cos (a) * rr), arrondi (c + std::sin (a) * rr), graduation);
        }
    const int rc = arrondi (r * 0.5);
    const double cran = juce::MathConstants<double>::twoPi / 24.0;
    for (int y = -r; y <= r; ++y)
        for (int x = -r; x <= r; ++x)
        {
            const double d = std::hypot ((double) x, (double) y);
            if (d > r + 0.35) continue;
            auto col = jupe;
            if (d > r - 1.2)
            {
                // couronne crantée : 12 crans, qui suivent la rotation du bouton
                double phi = std::atan2 ((double) y, (double) x) - angle;
                phi -= juce::MathConstants<double>::twoPi * std::floor (phi / juce::MathConstants<double>::twoPi);
                col = ((int) (phi / cran) % 2 == 0) ? jupeCran : jupe;
                if (x + y < -r * 0.5) col = jupeReflet;
            }
            if (d <= rc + 0.35)
            {
                col = alu;
                if (x + y < -rc * 0.6) col = aluClair;
                else if (d > rc - 0.8 && x + y > rc * 0.4) col = aluSombre;
            }
            pose (im, c + x, c + y, col);
        }
    for (double s = rc + 1.0; s <= r - 0.5; s += 0.5)
        pose (im, arrondi (c + std::cos (angle) * s), arrondi (c + std::sin (angle) * s), trait);
    return im;
}

// Sélecteur à bec (OCTAVE, WAVEFORM) : un disque noir prolongé d'un bec vers la position,
// un repère blanc jusqu'au bout du bec, un petit capuchon en aluminium au centre
juce::Image imageSelecteur (double angle, int r)
{
    const int n = 2 * r + 3, c = n / 2;
    const double base = r * 0.6, ca = std::cos (angle), sa = std::sin (angle);
    auto im = nouvelleImage (n, n);
    for (int y = -r - 1; y <= r + 1; ++y)
        for (int x = -r - 1; x <= r + 1; ++x)
        {
            const double d = std::hypot ((double) x, (double) y);
            const double le = x * ca + y * sa, travers = -x * sa + y * ca;   // le long du bec, en travers
            const bool disque = d <= base + 0.35;
            const bool bec = le >= 0.0 && le <= r + 0.3 && std::abs (travers) <= base * 0.8 * (1.0 - le / (r + 1.0)) + 0.6;
            if (! disque && ! bec) continue;
            auto col = jupe;
            if (x + y < -base * 0.7 && d > base - 1.4) col = jupeReflet;
            if (d <= 2.6) col = (x + y < -1) ? aluClair : alu;
            if (le > 3.0 && std::abs (travers) < 0.55) col = trait;
            pose (im, c + x, c + y, col);
        }
    return im;
}

// Écrou hexagonal d'une prise jack (11 × 11) : le trou noir au centre
juce::Image imagePrise()
{
    constexpr int n = 11;
    const float c = 5.0f, R = 5.4f;
    auto im = nouvelleImage (n, n);
    auto dedans = [&] (int x, int y)
    {
        const float dx = std::abs ((float) x - c), dy = std::abs ((float) y - c);
        return dy <= R * 0.866f && dx + dy * 0.577f <= R;
    };
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
        {
            if (! dedans (x, y)) continue;
            const float d = std::hypot ((float) x - c, (float) y - c);
            const bool hautGauche = (float) (x + y) < 2.0f * c - 0.5f;
            juce::Colour col (hautGauche ? 0xffd6d2cc : 0xffa29e98);
            if (! dedans (x - 1, y) || ! dedans (x + 1, y) || ! dedans (x, y - 1) || ! dedans (x, y + 1))
                col = juce::Colour (hautGauche ? 0xff8a867f : 0xff5f5b56);
            if (d <= 3.2f) col = juce::Colour (hautGauche ? 0xff6f6b66 : 0xff4f4b47);
            if (d <= 2.2f) col = juce::Colour (0xff0b0a0a);
            pose (im, x, y, col);
        }
    return im;
}

// Fiche d'un câble branché (9 × 9) : manchon de la couleur du câble, bout noir
juce::Image imageFiche (juce::Colour col)
{
    constexpr int n = 9;
    const float c = 4.0f;
    auto im = nouvelleImage (n, n);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
        {
            const float d = std::hypot ((float) x - c, (float) y - c);
            if (d > 4.3f) continue;
            auto k = col.darker (0.45f);
            if (d <= 3.4f) k = (x + y < 7) ? col.brighter (0.25f) : col;
            if (d <= 1.6f) k = juce::Colour (0xff1d1a19);
            pose (im, x, y, k);
        }
    return im;
}

// Diode ronde de n pixels ; lum de 0 (éteinte) à 1 (allumée)
struct TeintesDiode { juce::uint32 refletEteint, eteint, refletAllume, allume; };
const TeintesDiode diodeRouge { 0xff6a2418, 0xff3e140d, 0xffff8a6a, 0xffff3a22 };
const TeintesDiode diodeAmbre { 0xff6a4c1e, 0xff3e2b10, 0xffffdc96, 0xffffb03c };

juce::Image imageVoyant (int n, float lum, const TeintesDiode& t, bool lunette = false)
{
    const int m = lunette ? n + 2 : n;
    auto im = nouvelleImage (m, m);
    const float c = (float) (m / 2), rayon = (float) (n / 2);
    for (int y = 0; y < m; ++y)
        for (int x = 0; x < m; ++x)
        {
            const float d = std::hypot ((float) x - c, (float) y - c);
            if (d <= rayon + 0.2f)
            {
                const int o = lunette ? 1 : 0;
                const bool reflet = (x - o) + (y - o) < n - 2;
                const auto eteint = juce::Colour (reflet ? t.refletEteint : t.eteint);
                const auto allume = juce::Colour (reflet ? t.refletAllume : t.allume);
                pose (im, x, y, eteint.interpolatedWith (allume, lum));
            }
            else if (lunette && d <= rayon + 1.3f)
                pose (im, x, y, juce::Colour (0xff121010));
        }
    return im;
}

// Touche carrée de couleur (PLAY, HOLD, TAP, SYNC) : bord sombre, coins coupés, reflet en haut,
// épaisseur en bas ; enfoncée, elle descend d'un pixel ; allumée, son centre s'éclaire
juce::Image imageTouche (int n, juce::Colour corpsTouche, bool allumee, bool enfoncee)
{
    auto im = nouvelleImage (n, n);
    const auto face = allumee ? corpsTouche.brighter (0.18f) : corpsTouche;
    const auto bord = corpsTouche.darker (0.75f);
    const int dy = enfoncee ? 1 : 0;
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
        {
            const bool coin = (x == 0 || x == n - 1) && (y == 0 || y == n - 1);
            if (coin) continue;
            juce::Colour col = bord;
            const int ys = y - dy;
            if (x >= 1 && x <= n - 2 && y >= 1 && y <= n - 2)
            {
                col = face;
                if (ys >= n - 3) col = corpsTouche.darker (0.3f);          // l'épaisseur de la touche
                else if (ys <= 1 && ! enfoncee) col = face.brighter (0.35f);  // le reflet
                if (ys < 1) col = bord;
                if (allumee)
                {
                    const float d = std::hypot ((float) x - (float) (n / 2), (float) ys - (float) (n / 2 - 1));
                    if (d < n * 0.22f) col = col.interpolatedWith (juce::Colours::white, 0.55f);
                    else if (d < n * 0.32f) col = col.interpolatedWith (juce::Colours::white, 0.25f);
                }
            }
            pose (im, x, y, col);
        }
    return im;
}

// Levier à trois positions vu de face : écrou hexagonal et manette chromée penchée à gauche,
// droite au milieu, penchée à droite
juce::Image imageLevier (int position)
{
    constexpr int w = 21, h = 17;
    const float cx = 10.0f, cy = 9.0f, R = 4.6f;
    auto im = nouvelleImage (w, h);
    auto dedans = [&] (int x, int y)
    {
        const float dx = std::abs ((float) x - cx), dy = std::abs ((float) y - cy);
        return dy <= R * 0.866f && dx + dy * 0.577f <= R;
    };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            if (! dedans (x, y)) continue;
            const bool hautGauche = (float) (x + y) < cx + cy - 0.5f;
            juce::Colour col (hautGauche ? 0xffd6d2cc : 0xffa29e98);
            if (! dedans (x - 1, y) || ! dedans (x + 1, y) || ! dedans (x, y - 1) || ! dedans (x, y + 1))
                col = juce::Colour (hautGauche ? 0xff8a867f : 0xff5f5b56);
            if (std::hypot ((float) x - cx, (float) y - cy) <= 2.3f) col = juce::Colour (0xff2e2a28);
            pose (im, x, y, col);
        }
    // la manette, de l'axe vers la boule
    const float tx = cx + (float) (position - 1) * 6.0f, ty = position == 1 ? 1.8f : 2.8f;
    for (float s = 0.0f; s <= 1.0f; s += 0.02f)
    {
        const float x = cx + (tx - cx) * s, y = cy + (ty - cy) * s;
        pose (im, arrondi (x), arrondi (y), juce::Colour (0xffd9d6d0));
        pose (im, arrondi (x + 0.9f), arrondi (y + 0.3f), juce::Colour (0xff9d9993));
    }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            const float d = std::hypot ((float) x - tx, (float) y - ty);
            if (d <= 1.75f) pose (im, x, y, (x - tx) + (y - ty) < -0.5f ? juce::Colour (0xfffbfaf8) : juce::Colour (0xffc9c5bf));
        }
    return im;
}

// Petites icônes de forme d'onde, dessinées pixel par pixel (9 × 7)
const char* const icones[8][7] = {
    { "....#....", "...#.#...", "...#.#...", "..#...#..", ".#.....#.", ".#.....#.", "#.......#" },   // triangle
    { "...#.....", "..#.#....", "..#..#...", ".#...#...", ".#....#..", "#......#.", "#.......#" },   // scie
    { "#########", "#.......#", "#.###.#.#", "#.#.#.#.#", "#.#.###.#", "#.......#", "#########" },   // carré
    { "#########", "#.......#", "#.##....#", "#.##....#", "#.#####.#", "#.......#", "#########" },   // impulsion
    { "..#......", ".#.#.....", ".#.#.....", "#...#...#", ".....#.#.", ".....#.#.", "......#.." },   // sinus
    { "##......#", "..#.....#", "...##...#", ".....#..#", "......#.#", ".......##", "........#" },   // scie descendante
    { "........#", ".......##", "......#.#", ".....#..#", "...##...#", "..#.....#", "##......#" },   // rampe
    { "#####...#", "#...#...#", "#...#...#", "#...#...#", "#...#...#", "#...#...#", "#...#####" } }; // carré du LFO

juce::Image imageIcone (int sorte, juce::Colour encre)
{
    auto im = nouvelleImage (9, 7);
    for (int y = 0; y < 7; ++y)
        for (int x = 0; x < 9; ++x)
            if (icones[sorte][y][x] == '#') pose (im, x, y, encre);
    return im;
}

// Arc de cercle d'un pixel d'épaisseur, de rayon r ; angles de JUCE (0 = midi)
juce::Image imageArc (int r, float a0, float a1, juce::Colour encre)
{
    const int n = 2 * r + 3, c = n / 2;
    auto im = nouvelleImage (n, n);
    for (float a = a0; a <= a1; a += 0.25f / (float) r)
        pose (im, arrondi (c + r * std::sin (a)), arrondi (c - r * std::cos (a)), encre);
    return im;
}

// Masque des lettres d'un texte en Silkscreen : un pixel de la police = `unite` pixels de l'image,
// chaque pixel est plein ou vide. La ligne de base est 9 unités sous le haut de l'image.
juce::Image masqueTexte (const juce::String& t, int unite)
{
    const auto f = silkscreen (8.0f * (float) unite);
    const int w = (int) std::ceil (largeurTexte (f, t)) + 2 * unite, h = 12 * unite;
    auto im = nouvelleImage (w, h);
    {
        juce::Graphics g (im);
        juce::GlyphArrangement ga;
        ga.addLineOfText (f, t, (float) unite, 9.0f * (float) unite);
        g.setColour (juce::Colours::white);
        ga.draw (g);
    }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            im.setPixelAt (x, y, im.getPixelAt (x, y).getAlpha() >= 128 ? juce::Colours::white : juce::Colours::transparentBlack);
    return im;
}

// Lettres pleines, ou seulement leur contour (comme MOTHER sur la machine) : un pixel des lettres
// qui touche le vide est le trait, le reste devient creux
juce::Image lettres (const juce::String& t, int unite, juce::Colour encre, bool contour)
{
    const auto m = masqueTexte (t, unite);
    auto im = nouvelleImage (m.getWidth(), m.getHeight());
    auto plein = [&m] (int x, int y)
    {
        return x >= 0 && y >= 0 && x < m.getWidth() && y < m.getHeight() && m.getPixelAt (x, y).getAlpha() > 0;
    };
    for (int y = 0; y < m.getHeight(); ++y)
        for (int x = 0; x < m.getWidth(); ++x)
            if (plein (x, y) && (! contour || ! plein (x - 1, y) || ! plein (x + 1, y) || ! plein (x, y - 1) || ! plein (x, y + 1)))
                im.setPixelAt (x, y, encre);
    return im;
}

// Le masque d'un texte à la taille native de la police, gardé pour les fois suivantes
juce::Image masquePolice (const juce::String& t)
{
    juce::SharedResourcePointer<PolicesGrandmere> p;
    auto it = p->masques.find (t);
    if (it == p->masques.end()) it = p->masques.emplace (t, juce::NativeImageType().convert (masqueTexte (t, 1))).first;
    return it->second;
}

// Une image de la façade (bouton à tel angle, touche allumée, diode…), fabriquée la première fois
// qu'on la demande puis gardée telle que la carte graphique la veut : sous Direct2D, dessiner une
// image logicielle la recopie vers la carte à chaque fois.
juce::Image garde (const juce::String& cle, const std::function<juce::Image()>& fabriquer)
{
    juce::SharedResourcePointer<PolicesGrandmere> p;
    auto it = p->images.find (cle);
    if (it == p->images.end())
    {
        if (p->images.size() > 4000) p->images.clear();   // un bouton qu'on tourne laisse une image par angle
        it = p->images.emplace (cle, juce::NativeImageType().convert (fabriquer())).first;
    }
    return it->second;
}

juce::String hex (juce::Colour c) { return juce::String::toHexString ((int) c.getARGB()); }

// Texte sur une ligne : x selon la justification, y = milieu des capitales (la police n'a que des
// capitales). La police est rendue à sa taille native, chaque pixel plein ou vide, puis agrandie
// sans lissage, comme le reste de la façade : aux tailles non entières, le lissage refermait
// l'ouverture des C (« OSOILLATORS »).
void ecrire (juce::Graphics& g, const juce::String& t, float x, float y, float taille, juce::Colour c,
             juce::Justification j = juce::Justification::horizontallyCentred)
{
    const float u = unite (taille), w = largeur (t, taille);
    float x0 = x;
    if (j.testFlags (juce::Justification::horizontallyCentred)) x0 -= w * 0.5f;
    else if (j.testFlags (juce::Justification::right)) x0 -= w;
    // le masque a une colonne vide à gauche ; les capitales en occupent les rangées 4 à 8
    const float tx = std::round (x0 - u), ty = std::round (y - 6.5f * u);
    g.setColour (c);
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
    g.drawImageTransformed (masquePolice (t), juce::AffineTransform::scale (u).translated (tx, ty), true);
}

// ── Scotch ── (tel que dessiné pour Huit)
// beige translucide, fibres verticales tous les 3 px, reflet de 2 px en haut, lisière plus sombre
// de 3 px en bas, les deux bouts déchirés en dents de 3 px ; posé un peu de travers.
void scotch (juce::Graphics& g, juce::Rectangle<float> r, float degres,
             const std::function<void (juce::Graphics&, juce::Rectangle<float>)>& contenu)
{
    juce::Graphics::ScopedSaveState etat (g);
    g.addTransform (juce::AffineTransform::rotation (juce::degreesToRadians (degres), r.getCentreX(), r.getCentreY()));
    const float x0 = r.getX(), x1 = r.getRight(), y0 = r.getY(), h = r.getHeight();
    juce::Path forme;
    forme.startNewSubPath (x0, y0);
    forme.lineTo (x1, y0);
    const float droite[] = { 0.14f, 0.28f, 0.42f, 0.57f, 0.71f, 0.85f, 1.0f };
    for (int i = 0; i < 7; ++i) forme.lineTo (i % 2 == 0 ? x1 - 3.0f : x1, y0 + h * droite[i]);
    forme.lineTo (x0, y0 + h);
    const float gauche[] = { 0.86f, 0.72f, 0.58f, 0.43f, 0.29f, 0.15f };
    for (int i = 0; i < 6; ++i) forme.lineTo (i % 2 == 0 ? x0 + 3.0f : x0, y0 + h * gauche[i]);
    forme.closeSubPath();
    {
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (forme);
        g.setColour (juce::Colour (231, 219, 182).withAlpha (0.94f));
        g.fillRect (r);
        for (float x = x0; x < x1; x += 6.0f)
        {
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.fillRect (x, y0, 3.0f, h);
            g.setColour (juce::Colour (110, 90, 50).withAlpha (0.06f));
            g.fillRect (x + 3.0f, y0, 3.0f, h);
        }
        g.setColour (juce::Colours::white.withAlpha (0.22f));
        g.fillRect (x0, y0, r.getWidth(), 2.0f);
        g.setColour (juce::Colour (90, 70, 40).withAlpha (0.22f));
        g.fillRect (x0, y0 + h - 3.0f, r.getWidth(), 3.0f);
    }
    if (contenu) contenu (g, r);
}

// Cadre à bord de couleur (modules, main gauche)
void cadre (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour interieur, juce::Colour bord, float epaisseur = 2.0f)
{
    r = r.toNearestInt().toFloat();
    g.setColour (bord);
    g.fillRect (r);
    g.setColour (interieur);
    g.fillRect (r.reduced (epaisseur));
}

// ── La machine ──
// Couleurs de la façade (photos de la machine) : seuls ARP/SEQ, OSCILLATORS, FILTER et SPRING
// REVERB sont peints ; les autres modules sont noirs, cernés d'un filet clair
struct Sec { float x0, y0, x1, y1; const char* title; };
const Sec secs[] = { { 287, 150, 385, 527, "ARP/SEQ" }, { 398, 150, 600, 527, "MODULATION" },
                     { 611, 150, 811, 527, "OSCILLATORS" }, { 822, 150, 922, 527, "MIXER" },
                     { 946, 150, 1047, 527, "UTILITIES" }, { 1058, 150, 1259, 527, "FILTER" },
                     { 1270, 150, 1471, 527, "ENVELOPE" }, { 1482, 150, 1583, 415, "OUTPUT" },
                     { 1482, 428, 1583, 527, "SPRING REVERB" } };

struct JackInfo { float x, y; const char* label; };
const JackInfo jacks[gm::NumJacks] = {
    { 337, 186, "GATE OUT" }, { 307, 226, "KB OUT" }, { 366, 226, "KB VEL OUT" },
    { 422, 186, "RATE IN" }, { 577, 186, "WAVE OUT" }, { 466, 226, "SYNC IN" }, { 522, 226, "S/H OUT" },
    { 661, 186, "WAVE OUT" }, { 633, 226, "PITCH IN" }, { 688, 226, "PWM IN" },
    { 762, 186, "WAVE OUT" }, { 734, 226, "PITCH IN" }, { 790, 226, "LIN FM IN" },
    { 846, 186, "OSC 1 IN" }, { 900, 186, "OSC 2 IN" }, { 846, 226, "NOISE IN" }, { 900, 226, "OUTPUT" },
    { 968, 186, "" }, { 1023, 186, "" }, { 968, 226, "" }, { 1023, 226, "" },
    { 968, 354, "INPUT" }, { 1023, 354, "OUTPUT" }, { 968, 493, "INPUT" }, { 1023, 493, "OUTPUT" },
    { 1081, 186, "INPUT" }, { 1236, 186, "OUTPUT" }, { 1131, 226, "ENV AMT IN" }, { 1186, 226, "CUTOFF IN" },
    { 1370, 186, "TRIGGER IN" }, { 1320, 226, "+ ENV OUT" }, { 1421, 226, "- ENV OUT" },
    { 1532, 186, "VCA AMT IN" }, { 1504, 226, "VCA IN" }, { 1560, 226, "REVERB IN" },
};

juce::Point<float> jackCentre (int j) { return at (jacks[j].x, jacks[j].y); }

// Couleur du module sous un point (coordonnées du dessin du manuel)
juce::Colour sectionAt (float x, float y)
{
    if (y < 150.0f || y > 527.0f) return noir;
    if (x >= 287 && x <= 385) return jaune;
    if (x >= 611 && x <= 811) return bleu;
    if (x >= 1058 && x <= 1259) return vert;
    if (x >= 1482 && x <= 1583 && y >= 428) return rouge;
    return noir;
}
juce::Colour inkAt (float x, float y) { return sectionAt (x, y) == noir ? blanc : noir; }

// Le module qui contient un point, en pixels de la façade (vide hors des modules)
juce::Rectangle<float> moduleAt (float x, float y)
{
    for (auto& sc : secs)
        if (x >= sc.x0 && x <= sc.x1 && y >= sc.y0 && y <= sc.y1) return box (sc.x0, sc.y0, sc.x1, sc.y1);
    return {};
}

const juce::Colour cableColours[] = { juce::Colour (0xffd8452f), juce::Colour (0xffe8b32c), juce::Colour (0xff3d7fc4),
                                      juce::Colour (0xff4caa6a), juce::Colour (0xffe07a2c), juce::Colour (0xff9a6bc8) };

constexpr float selStart = juce::MathConstants<float>::twoPi - 0.87f, selEnd = juce::MathConstants<float>::twoPi + 0.87f;
constexpr float knobStart = juce::MathConstants<float>::pi * 1.2f, knobEnd = juce::MathConstants<float>::pi * 2.8f;

// ── Le bandeau du nom ──
// Les quatre réglages cachés de la machine (face arrière et réglages globaux) sont à nous : leurs
// noms sont en français, sur une bande de scotch, comme sur une console. Ce sont les noms que voit
// l'hôte.
const juce::Rectangle<float> bandeau = box (287, 538, 1583, 600).toNearestInt().toFloat();
const char* const nomsReglages[4] = { "ACCORD FIN", "PLAGE DU PITCH", "PLAGE OSC 2", "GLIDE EN LEGATO" };
constexpr float yReglagesBoutons = 443.0f, yReglagesScotch = 474.0f;
// les noms sont posés l'un après l'autre depuis le bout droit du bandeau ; chaque réglage est
// au-dessus de son nom
float xReglage (int i)
{
    float x = bandeau.getRight() - 16.0f;   // le bout droit du dernier nom
    for (int k = 3; k > i; --k)
        x -= largeur (nomsReglages[k], tLibelle) + 14.0f;
    return x - largeur (nomsReglages[i], tLibelle) * 0.5f;
}

// La diode SYNCHRO de l'ARP/SEQ (à nous aussi : la machine se cale seule sur l'horloge MIDI)
const juce::Rectangle<float> zoneSynchro { 18.0f, 204.0f, 98.0f, 20.0f };
constexpr float xDiodeSynchro = 29.0f;

// ── PRÉRÉGLAGES ── notre ajout, comme sur Six-Trente : un scotch dans la main gauche, entre les
// boutons PLAY/HOLD/TAP et les molettes ; un clic ouvre la liste des préréglages d'usine.
class Prereglages : public juce::Component
{
public:
    explicit Prereglages (GrandmereProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

    static juce::Rectangle<float> zone()
    {
        const juce::String t = fr ("PRÉRÉGLAGES");
        const float w = largeur (t, 8.0f) + 30.0f, h = std::round (5.0f * unite (8.0f)) + 11.0f;
        const auto c = at (372.0f, 737.0f);
        return juce::Rectangle<float> (w, h).withCentre (c);
    }

    void paint (juce::Graphics& g) override
    {
        scotch (g, getLocalBounds().toFloat().reduced (1.0f), -1.0f, [] (juce::Graphics& gg, juce::Rectangle<float> rr)
        {
            const juce::String t = fr ("PRÉRÉGLAGES");
            const float cx = rr.getCentreX() - 6.0f;
            ecrire (gg, t, cx, rr.getCentreY(), 8.0f, encreScotch);
            const float x = cx + largeur (t, 8.0f) * 0.5f + 7.0f, y = rr.getCentreY();
            juce::Path tri;
            tri.addTriangle (x - 4.0f, y - 2.0f, x + 4.0f, y - 2.0f, x, y + 3.0f);
            gg.setColour (encreScotch);
            gg.fillPath (tri);
        });
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        // 1..999 : mes préréglages ; 1001.. : usine ; 2001 : enregistrer ; 2002 : ouvrir le dossier
        juce::PopupMenu m;
        const auto mes = proc.mesPrereglages();
        m.addSectionHeader (fr ("Mes préréglages"));
        if (mes.isEmpty())
            m.addItem (-1, fr ("(aucun pour l'instant)"), false);
        for (int i = 0; i < mes.size() && i < 999; ++i)
        {
            const auto nom = mes[i].getFileNameWithoutExtension();
            m.addItem (i + 1, nom, true, nom == proc.prereglageCourant);
        }
        m.addSeparator();
        m.addItem (2001, fr ("Enregistrer le patch…"));
        m.addItem (2002, fr ("Ouvrir le dossier"));
        m.addSeparator();
        m.addSectionHeader (fr ("Préréglages d'usine"));
        for (int i = 0; i < proc.getNumPrograms(); ++i)
            m.addItem (1001 + i, proc.getProgramName (i), true,
                       proc.prereglageCourant.isEmpty() && i == proc.getCurrentProgram());
        juce::Component::SafePointer<Prereglages> moi (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [moi, mes] (int choix)
        {
            if (moi == nullptr || choix <= 0) return;
            auto& p = moi->proc;
            if (choix <= mes.size())
            {
                if (! p.chargerPrereglage (mes[choix - 1]))
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, fr ("Préréglage illisible"),
                                                            mes[choix - 1].getFileName() + fr (" n'est pas un préréglage de Grand-mère, ou il est abîmé."),
                                                            {}, moi.getComponent());
            }
            else if (choix >= 1001 && choix < 2000)
            {
                p.setCurrentProgram (choix - 1001);
                p.updateHostDisplay (juce::AudioProcessor::ChangeDetails().withProgramChanged (true));
            }
            else if (choix == 2001) moi->demanderNom();
            else if (choix == 2002)
            {
                const auto dossier = GrandmereProcessor::dossierPrereglages();
                if (dossier.createDirectory()) dossier.startAsProcess();
                else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, fr ("Dossier introuvable"),
                                                             fr ("Impossible de créer ") + dossier.getFullPathName(), {}, moi.getComponent());
            }
        });
    }

    // Le nom du patch, puis l'enregistrement ; un nom déjà pris demande confirmation
    void demanderNom()
    {
        auto* fenetre = new juce::AlertWindow (fr ("Enregistrer le patch"), fr ("Nom du préréglage :"), juce::MessageBoxIconType::NoIcon, this);
        fenetre->addTextEditor ("nom", proc.prereglageCourant);
        fenetre->addButton ("Enregistrer", 1, juce::KeyPress (juce::KeyPress::returnKey));
        fenetre->addButton ("Annuler", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<Prereglages> moi (this);
        fenetreNom = fenetre;
        fenetre->enterModalState (true, juce::ModalCallbackFunction::create ([moi, fenetre] (int r)
        {
            if (moi == nullptr || r != 1) return;
            const auto saisi = fenetre->getTextEditorContents ("nom").trim();
            auto nom = juce::File::createLegalFileName (saisi).trim();
            // noms réservés par Windows (CON, NUL, COM1…) : ils désignent un périphérique, pas un fichier
            static const juce::StringArray reserves { "CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4",
                                                      "COM5", "COM6", "COM7", "COM8", "COM9", "LPT1", "LPT2", "LPT3",
                                                      "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9" };
            if (reserves.contains (nom.upToFirstOccurrenceOf (".", false, false), true)) nom = "_" + nom;
            if (nom.isEmpty() || nom.containsOnly ("."))
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, fr ("Nom vide"),
                                                        fr ("Donne un nom au préréglage."), {}, moi.getComponent());
                return;
            }
            const auto f = GrandmereProcessor::dossierPrereglages().getChildFile (nom + GrandmereProcessor::extensionPrereglage);
            auto enregistrer = [moi, f]
            {
                if (moi == nullptr) return;
                if (! moi->proc.enregistrerPrereglage (f))
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, fr ("Enregistrement impossible"),
                                                            f.getFullPathName(), {}, moi.getComponent());
            };
            if (! f.existsAsFile()) { enregistrer(); return; }
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, fr ("Remplacer ?"),
                                                fr ("Un préréglage « ") + nom + fr (" » existe déjà. Le remplacer ?"),
                                                "Remplacer", "Annuler", moi.getComponent(),
                                                juce::ModalCallbackFunction::create ([enregistrer] (int ok) { if (ok == 1) enregistrer(); }));
        }), true);
    }

    // la fenêtre du nom vit hors de la façade : on la ferme avec elle (sinon elle resterait ouverte,
    // et « Enregistrer » ne ferait plus rien)
    ~Prereglages() override
    {
        if (fenetreNom != nullptr) fenetreNom->exitModalState (0);
    }

private:
    GrandmereProcessor& proc;
    juce::Component::SafePointer<juce::AlertWindow> fenetreNom;
};
} // namespace

//==============================================================================
GrandmereLook::GrandmereLook()
{
    setColour (juce::BubbleComponent::backgroundColourId, toucheBlanche);
    setColour (juce::BubbleComponent::outlineColourId, noir);
    setColour (juce::TooltipWindow::textColourId, noir);
    setDefaultSansSerifTypeface (polices->silkscreen);
}

juce::Font GrandmereLook::getSliderPopupFont (juce::Slider&) { return police (12.8f); }
int GrandmereLook::getSliderPopupPlacement (juce::Slider&) { return juce::BubbleComponent::above; }

void GrandmereLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                      float start, float end, juce::Slider& s)
{
    const auto kind = s.getProperties()["kind"].toString();
    const int r = (int) s.getProperties()["r"], ecart = (int) s.getProperties()["ecart"];
    const auto ink = juce::Colour ((juce::uint32) (juce::int64) s.getProperties().getWithDefault ("ink", (juce::int64) blanc.getARGB()));
    const double demiTour = juce::MathConstants<double>::halfPi;
    // la course est découpée en 512 positions : invisible à ce rayon, mais une automation ou un geste ne
    // fabriquent plus une image neuve à chaque angle (le cache reste petit et sert vraiment)
    pos = std::round (pos * 512.0f) / 512.0f;
    const double angle = (double) (start + pos * (end - start)) - demiTour;   // 0 = 3 h, comme le dessin
    const auto c = juce::Rectangle<int> (x, y, w, h).toFloat().getCentre();
    if (kind == "selector")
        dessinerCentre (g, garde ("S" + juce::String (angle, 9) + "/" + juce::String (r),
                                  [&] { return imageSelecteur (angle, r); }), c);
    else
    {
        const auto graduation = ink == blanc ? blancPale : noir;
        const double debut = start - demiTour, fin = end - demiTour;
        const auto cle = "B" + juce::String (angle, 9) + "/" + juce::String (r) + "/" + juce::String (ecart) + "/"
                       + hex (graduation) + "/" + juce::String (debut, 9) + "/" + juce::String (fin, 9);
        dessinerCentre (g, garde (cle, [&] { return imageBouton (angle, r, ecart, graduation, debut, fin); }), c);
    }
}

void GrandmereLook::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                      juce::Slider::SliderStyle, juce::Slider& s)
{
    const auto r = juce::Rectangle<int> (x, y, w, h).toFloat();
    if (s.getProperties()["kind"] == "wheel")
    {
        // Molette blanche dans sa fente : les rainures défilent avec la position, l'ombre de la
        // courbure assombrit le haut et le bas, un repère sombre marque la position
        g.setColour (juce::Colour (0xff0c0b0a));
        g.fillRect (r);
        const auto m = r.reduced (px, px);
        const float centre = m.getCentreY(), demi = m.getHeight() * 0.5f;
        for (float yy = m.getY(); yy < m.getBottom(); yy += px)
        {
            const int rang = (int) std::floor ((yy - pos) / px);
            auto col = (((rang % 3) + 3) % 3 == 0) ? juce::Colour (0xffb5ada2) : moletteBlanc;
            const float t = std::abs (yy + px * 0.5f - centre) / demi;
            col = col.darker (0.55f * t * t);
            g.setColour (col);
            g.fillRect (m.getX(), yy, m.getWidth(), px);
            g.setColour (col.brighter (0.12f));
            g.fillRect (m.getX(), yy, px, px);
            g.setColour (col.darker (0.25f));
            g.fillRect (m.getRight() - px, yy, px, px);
        }
        g.setColour (noir);
        g.fillRect (m.getX(), std::round (pos) - px, m.getWidth(), 2.0f * px);
        return;
    }

    // Fader SUSTAIN : graduations en pixels, fente sombre, curseur crème à rainure
    const float x0 = std::round (r.getX()), w0 = std::round (r.getWidth());
    for (int i = 0; i <= 30; ++i)
    {
        const float yy = std::round (r.getY() + 6.0f + (r.getHeight() - 12.0f) * (float) i / 30.0f);
        const bool major = i % 5 == 0;
        g.setColour (major ? blanc : blancPale);
        const float marge = major ? 2.0f : 10.0f;
        g.fillRect (x0 + marge, yy - 1.0f, w0 - 2.0f * marge, major ? px : 1.0f);
    }
    g.setColour (juce::Colour (0xff0c0b0a));
    g.fillRect (std::round (r.getCentreX()) - px, r.getY() + 4.0f, 2.0f * px, r.getHeight() - 8.0f);
    auto cap = juce::Rectangle<float> (std::round (r.getWidth() * 0.8f / 2.0f) * 2.0f, 26.0f).withCentre ({ std::round (r.getCentreX()), std::round (pos) });
    g.setColour (juce::Colour (0xff0c0b0a));
    g.fillRect (cap.expanded (px));
    g.setColour (moletteBlanc);
    g.fillRect (cap);
    g.setColour (juce::Colour (0xfff8f5f0));
    g.fillRect (cap.withHeight (px));
    g.setColour (juce::Colour (0xffb5ada2));
    g.fillRect (cap.withTrimmedTop (cap.getHeight() - px));
    g.setColour (noir);
    g.fillRect (cap.getX(), cap.getCentreY() - 1.0f, cap.getWidth(), px);
}

void GrandmereLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool)
{
    const bool on = b.getToggleState();
    if (b.getProperties()["kind"] == "led")
    {
        // diode ambre dans sa lunette ; la zone cliquable peut être plus grande que la diode
        auto c = b.getLocalBounds().toFloat().getCentre();
        if (b.getProperties().contains ("ledX")) c.x = (float) b.getProperties()["ledX"];
        dessinerCentre (g, garde (on ? "V7a/1" : "V7a/0", [on] { return imageVoyant (7, on ? 1.0f : 0.0f, diodeAmbre, true); }), c);
        return;
    }
    // Touche SYNC : carré rouge, qui s'allume quand la synchro est engagée
    const bool enfoncee = b.isDown();
    dessinerCentre (g, garde ("T19/" + hex (rouge) + "/" + juce::String ((int) on) + juce::String ((int) enfoncee),
                              [=] { return imageTouche (19, rouge, on, enfoncee); }),
                    b.getLocalBounds().toFloat().getCentre());
}

//==============================================================================
Switch3::Switch3 (juce::RangedAudioParameter* param)
    : attachment (*param, [this] (float v) { position = juce::roundToInt (v); repaint(); }, nullptr)
{
    attachment.sendInitialUpdate();
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void Switch3::paint (juce::Graphics& g)
{
    dessinerCentre (g, garde ("L" + juce::String (position), [this] { return imageLevier (position); }),
                    getLocalBounds().toFloat().getCentre());
}

void Switch3::mouseDown (const juce::MouseEvent& e)
{
    // clic sur le tiers gauche, central ou droit
    const int pos = juce::jlimit (0, 2, (int) (e.position.x / (float) getWidth() * 3.0f));
    attachment.setValueAsCompleteGesture ((float) pos);
}

//==============================================================================
ArpButton::ArpButton (GrandmereProcessor& p, int w, juce::Colour c, const char* litParam)
    : proc (p), which (w), colour (c)
{
    if (litParam != nullptr) litValue = proc.apvts.getRawParameterValue (litParam);
    lit = litValue != nullptr && litValue->load() > 0.5f;   // allumé dès l'ouverture de la fenêtre
    startTimerHz (15);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void ArpButton::timerCallback()
{
    const bool now = litValue != nullptr && litValue->load() > 0.5f;
    if (now != lit) { lit = now; repaint(); }
}

void ArpButton::paint (juce::Graphics& g)
{
    const bool allumee = lit || down;
    dessinerCentre (g, garde ("T17/" + hex (colour) + "/" + juce::String ((int) allumee) + juce::String ((int) down),
                              [=] { return imageTouche (17, colour, allumee, down); }),
                    getLocalBounds().toFloat().getCentre());
}

void ArpButton::mouseDown (const juce::MouseEvent&)
{
    down = true;
    repaint();
    proc.pressButton (which);
}

void ArpButton::mouseUp (const juce::MouseEvent&)
{
    down = false;
    repaint();
}

void StepLed::timerCallback()
{
    const int n = proc.stepFlash.load();
    const float avant = glow;
    if (n != seen) { seen = n; glow = 1.0f; }
    else glow = glow < 0.04f ? 0.0f : glow * 0.7f;
    if (std::abs (glow - avant) > 0.005f) repaint();
}

void StepLed::paint (juce::Graphics& g)
{
    const float lueur = glow;
    dessinerCentre (g, garde ("V5r/" + juce::String (lueur, 9), [lueur] { return imageVoyant (5, lueur, diodeRouge); }),
                    getLocalBounds().toFloat().getCentre());
}

//==============================================================================
void ClavierPixel::drawWhiteNote (int note, juce::Graphics& g, juce::Rectangle<float> area, bool isDown, bool isOver,
                                  juce::Colour, juce::Colour)
{
    const float x0 = std::round (area.getX()), x1 = std::round (area.getRight()) - px;
    const float y0 = std::round (area.getY()), y1 = std::round (area.getBottom());
    const float w = x1 - x0, levre = isDown ? 2.0f * px : 4.0f * px;
    g.setColour (toucheBlanche);
    g.fillRect (x0, y0, w, y1 - y0);
    // l'ombre du rebord de la caisse, en haut
    g.setColour (juce::Colour (0xffc9c0b4));
    g.fillRect (x0, y0, w, 2.0f * px);
    g.setColour (juce::Colour (0xffe0d8cd));
    g.fillRect (x0, y0 + 2.0f * px, w, px);
    // le reflet du bord gauche
    g.setColour (juce::Colour (0xfffbf8f4));
    g.fillRect (x0, y0 + 3.0f * px, px, y1 - y0 - 3.0f * px - levre);
    if (isDown || isOver)
    {
        g.setColour (ambre.withAlpha (isDown ? 0.4f : 0.14f));
        g.fillRect (x0, y0 + 3.0f * px, w, y1 - y0 - 3.0f * px - levre);
    }
    // le nez de la touche, en bas
    g.setColour (juce::Colour (0xffd8cfc3));
    g.fillRect (x0, y1 - levre, w, levre);
    g.setColour (juce::Colour (0xffaea599));
    g.fillRect (x0, y1 - px, w, px);

    const auto texte = getWhiteNoteText (note);
    if (texte.isNotEmpty())
        ecrire (g, texte, x0 + w * 0.5f, y1 - levre - 12.0f, tPetit, juce::Colour (0xff8a8278));
}

void ClavierPixel::drawBlackNote (int, juce::Graphics& g, juce::Rectangle<float> area, bool isDown, bool isOver, juce::Colour)
{
    const float x0 = std::round (area.getX()), x1 = std::round (area.getRight());
    const float y0 = std::round (area.getY()), y1 = std::round (area.getBottom());
    const float w = x1 - x0, nez = isDown ? 3.0f * px : 6.0f * px;
    g.setColour (toucheNoire);
    g.fillRect (x0, y0, w, y1 - y0);
    // le dessus, un peu plus clair que les flancs, avec un reflet à gauche
    g.setColour (juce::Colour (0xff2c2829));
    g.fillRect (x0 + px, y0, w - 2.0f * px, y1 - y0 - nez - px);
    g.setColour (juce::Colour (0xff474043));
    g.fillRect (x0 + px, y0 + 2.0f * px, px, y1 - y0 - nez - 4.0f * px);
    if (isDown || isOver)
    {
        g.setColour (ambre.withAlpha (isDown ? 0.45f : 0.16f));
        g.fillRect (x0 + px, y0, w - 2.0f * px, y1 - y0 - nez - px);
    }
    // le nez, plus clair : on voit la pente de la touche
    g.setColour (juce::Colour (0xff4f494b));
    g.fillRect (x0 + px, y1 - nez, w - 2.0f * px, nez - px);
}

//==============================================================================
PatchLayer::PatchLayer (GrandmereProcessor& p, std::function<juce::Point<float> (int)> pos)
    : proc (p), jackPos (std::move (pos))
{
    cables = proc.getCables();
    startTimerHz (5);
}

void PatchLayer::timerCallback()
{
    // l'hôte peut recharger un état pendant que l'interface est ouverte
    auto now = proc.getCables();
    if (now != cables && dragFrom < 0) { changeCables (std::move (now)); repaint(); }
}

int PatchLayer::jackAt (juce::Point<float> pt) const
{
    for (int j = 0; j < gm::NumJacks; ++j)
        if (jackPos (j).getDistanceFrom (pt) < 12.0f) return j;
    return -1;
}

bool PatchLayer::hitTest (int x, int y)
{
    return dragFrom >= 0 || jackAt ({ (float) x, (float) y }) >= 0;
}

// Câble en pixels : la courbe du câble qui pend est tracée dans une image au pas du dessin
// (2 pixels de la façade), avec son ombre portée, un flanc sombre en bas et un reflet en haut
void PatchLayer::drawCable (juce::Graphics& g, juce::Point<float> a, juce::Point<float> b, juce::Colour col) const
{
    const float sag = 35.0f + a.getDistanceFrom (b) * 0.3f;
    const juce::Point<float> p1 = a.translated (0, sag), p2 = b.translated (0, sag);
    auto bezier = [&] (float t)
    {
        const float u = 1.0f - t;
        return a * (u * u * u) + p1 * (3.0f * u * u * t) + p2 * (3.0f * u * t * t) + b * (t * t * t);
    };
    // la boîte englobante, au pas du dessin
    float xmin = std::min (a.x, b.x), xmax = std::max (a.x, b.x), ymin = std::min (a.y, b.y), ymax = std::max (a.y, b.y);
    for (float t = 0.0f; t <= 1.0f; t += 0.02f)
    {
        const auto p = bezier (t);
        xmin = std::min (xmin, p.x); xmax = std::max (xmax, p.x); ymin = std::min (ymin, p.y); ymax = std::max (ymax, p.y);
    }
    const juce::Rectangle<float> boite (xmin, ymin, xmax - xmin, ymax - ymin);
    const int ox = (int) std::floor (boite.getX() / px) - 4, oy = (int) std::floor (boite.getY() / px) - 4;
    const int w = (int) std::ceil (boite.getWidth() / px) + 9, h = (int) std::ceil (boite.getHeight() / px) + 9;
    std::vector<juce::uint8> masque ((size_t) (w * h), 0);   // 1 : flanc, 2 : corps
    const float longueur = a.getDistanceFrom (p1) + p1.getDistanceFrom (p2) + p2.getDistanceFrom (b);
    const float pas = 1.0f / std::max (8.0f, longueur / px * 3.0f);
    for (int passe = 1; passe <= 2; ++passe)
    {
        const float rayon = passe == 1 ? 1.75f : 1.15f, decalage = passe == 1 ? 0.0f : -0.35f;
        for (float t = 0.0f; t <= 1.0f + pas * 0.5f; t += pas)
        {
            const auto p = bezier (std::min (t, 1.0f));
            const float cx = p.x / px - (float) ox, cy = p.y / px - (float) oy + decalage;
            for (int y = (int) std::floor (cy - rayon); y <= (int) std::ceil (cy + rayon); ++y)
                for (int x = (int) std::floor (cx - rayon); x <= (int) std::ceil (cx + rayon); ++x)
                    if (x >= 0 && y >= 0 && x < w && y < h && std::hypot ((float) x - cx, (float) y - cy) <= rayon)
                        masque[(size_t) (y * w + x)] = (juce::uint8) passe;
        }
    }
    auto ombre = nouvelleImage (w, h), cable = nouvelleImage (w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            const auto m = masque[(size_t) (y * w + x)];
            if (m == 0) continue;
            ombre.setPixelAt (x, y, juce::Colours::black.withAlpha (0.35f));
            const bool reflet = m == 2 && (y == 0 || masque[(size_t) ((y - 1) * w + x)] != 2);
            cable.setPixelAt (x, y, m == 1 ? col.darker (0.55f) : (reflet ? col.brighter (0.35f) : col));
        }
    dessiner (g, ombre, (float) (ox + 1) * px, (float) (oy + 2) * px);
    dessiner (g, cable, (float) ox * px, (float) oy * px);
    const auto fiche = garde ("F" + hex (col), [col] { return imageFiche (col); });
    dessinerCentre (g, fiche, a);
    dessinerCentre (g, fiche, b);
}

void PatchLayer::paint (juce::Graphics& g)
{
    if (! cables.empty())
        dessinCables.dessiner (g, getWidth(), getHeight(), [this] (juce::Graphics& gg)
        {
            for (auto& [s, d] : cables)
                drawCable (gg, jackPos (s), jackPos (d), cableColours[(size_t) (s * 7 + d) % std::size (cableColours)]);
        });
    if (dragFrom >= 0)
        drawCable (g, jackPos (dragFrom), dragPos, toucheBlanche);
}

void PatchLayer::mouseDown (const juce::MouseEvent& e)
{
    const int j = jackAt (e.position);
    if (j < 0) return;
    dragFrom = j;
    dragPos = e.position;
    // Sur une entrée ou un multiple déjà branché, on reprend le câble par ce bout
    if (gm::kindOf (j) != gm::JackKind::Out)
        for (auto it = cables.begin(); it != cables.end(); ++it)
            if (it->first == j || it->second == j)
            {
                dragFrom = it->first == j ? it->second : it->first;
                cables.erase (it);
                proc.setCables (cables);
                dessinCables.oublier();
                break;
            }
    repaint();
}

void PatchLayer::mouseDrag (const juce::MouseEvent& e)
{
    dragPos = e.position;
    // seule la zone du câble tiré (avant et après) est redessinée, pas toute la façade : la courbe
    // reste dans l'enveloppe de ses quatre points de contrôle (voir drawCable), plus ombre et fiches
    const auto a = jackPos (dragFrom), b = dragPos;
    const float sag = 35.0f + a.getDistanceFrom (b) * 0.3f;
    const auto zone = juce::Rectangle<float> (a, b).getUnion (juce::Rectangle<float> (a.translated (0, sag), b.translated (0, sag)))
                          .expanded (12.0f * px).getSmallestIntegerContainer();
    repaint (zone.getUnion (zoneTiree));
    zoneTiree = zone;
}

void PatchLayer::mouseUp (const juce::MouseEvent& e)
{
    const int k = jackAt (e.position);
    int s, d;
    if (dragFrom >= 0 && k >= 0 && gm::orient (dragFrom, k, s, d))
    {
        // une entrée et une prise du multiple ne prennent qu'un câble à la fois
        cables.erase (std::remove_if (cables.begin(), cables.end(), [&] (const Cable& c)
        {
            for (int end : { s, d })
                if (gm::kindOf (end) != gm::JackKind::Out && (c.first == end || c.second == end)) return true;
            return false;
        }), cables.end());
        cables.emplace_back (s, d);
        proc.setCables (cables);
        dessinCables.oublier();
    }
    dragFrom = -1;
    repaint();
}

void PatchLayer::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int j = jackAt (e.position);
    if (j < 0) return;
    cables.erase (std::remove_if (cables.begin(), cables.end(),
                                  [j] (const Cable& c) { return c.first == j || c.second == j; }), cables.end());
    proc.setCables (cables);
    dessinCables.oublier();
    dragFrom = -1;
    repaint();
}

//==============================================================================
juce::Slider& Panel::knob (const char* id, float x, float y, const char* kind)
{
    auto s = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox);
    const juce::String k (kind);
    const bool selector = k == "selector";
    // rayon de la jupe et écart des graduations, en pixels du dessin
    int r = 11, ecart = 3;
    if (k == "big")              r = 18;
    else if (k == "small")      { r = 8; ecart = 0; }
    else if (k == "glide")      { r = 12; ecart = 0; }
    else if (selector)          { r = 13; ecart = 0; }
    s->getProperties().set ("kind", kind);
    s->getProperties().set ("r", r);
    s->getProperties().set ("ecart", ecart);
    s->setRotaryParameters (selector ? selStart : knobStart, selector ? selEnd : knobEnd, true);
    s->setPopupDisplayEnabled (true, true, this);
    const int cote = (2 * (r + ecart) + 3) * (int) px;
    const auto c = at (x, y);
    s->setBounds (juce::Rectangle<int> (cote, cote).withCentre ({ juce::roundToInt (c.x), juce::roundToInt (c.y) }));
    s->getProperties().set ("ink", (juce::int64) inkAt (x, y).getARGB());
    sliderAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, *s));
    if (auto* param = proc.apvts.getParameter (id))
        s->setDoubleClickReturnValue (true, (double) param->convertFrom0to1 (param->getDefaultValue()));
    addAndMakeVisible (*s);
    auto& ref = *s;
    widgets.push_back (std::move (s));
    return ref;
}

void Panel::sw (const char* id, float x, float y)
{
    auto s = std::make_unique<Switch3> (proc.apvts.getParameter (id));
    const auto c = at (x, y);
    s->setBounds (juce::Rectangle<int> (56, 36).withCentre ({ juce::roundToInt (c.x), juce::roundToInt (c.y) }));
    addAndMakeVisible (*s);
    widgets.push_back (std::move (s));
}

// Fenêtre fermée en plein geste (raccourci de l'hôte, piste supprimée) : la molette revient au centre
// et les touches tenues à la souris sont relâchées, sinon le pitch ou la note resteraient bloqués
Panel::~Panel()
{
    proc.uiBend = 0.0f;
    // changer de canal fait relâcher par le clavier les seules touches qu'il tient (souris), pas les
    // notes venues de l'hôte (resetAnyKeysInUse est privé)
    const int canal = keyboard.getMidiChannel();
    keyboard.setMidiChannel (canal == 16 ? 15 : canal + 1);
}

void Panel::timerCallback()
{
    if (arpSync == nullptr) arpSync = proc.apvts.getRawParameterValue ("arpSync");
    const bool sync = arpSync->load() > 0.5f;
    rateDiv->setVisible (sync);
    rateFree->setVisible (! sync);
}

Panel::Panel (GrandmereProcessor& p)
    : proc (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard),
      patch (p, [] (int j) { return jackCentre (j); })
{
    // ARP/SEQ : deux boutons RATE superposés, un seul visible selon SYNC
    rateDiv = &knob ("arpDiv", 337, 292);
    rateFree = &knob ("arpHz", 337, 292);
    {
        // SYNCHRO : la diode et son scotch, tout est cliquable
        auto b = std::make_unique<juce::ToggleButton>();
        b->getProperties().set ("kind", "led");
        b->setBounds (zoneSynchro.toNearestInt());
        b->getProperties().set ("ledX", xDiodeSynchro - zoneSynchro.getX());
        b->setMouseCursor (juce::MouseCursor::PointingHandCursor);
        buttonAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "arpSync", *b));
        addAndMakeVisible (*b);
        widgets.push_back (std::move (b));
    }
    timerCallback();
    startTimerHz (10);
    sw ("arpMode", 337, 370);
    sw ("arpDir", 337, 428);
    sw ("arpOct", 337, 485);
    {
        auto led = std::make_unique<StepLed> (proc);
        const auto c = at (365, 262);
        led->setBounds (juce::Rectangle<int> (12, 12).withCentre ({ juce::roundToInt (c.x), juce::roundToInt (c.y) }));
        led->setInterceptsMouseClicks (false, false);
        addAndMakeVisible (*led);
        widgets.push_back (std::move (led));
    }
    {
        auto pr = std::make_unique<Prereglages> (proc);
        pr->setBounds (Prereglages::zone().toNearestInt());
        addAndMakeVisible (*pr);
        widgets.push_back (std::move (pr));
    }
    // MODULATION
    knob ("lfoRate", 499, 292);
    knob ("pitchAmt", 448, 385);
    knob ("cutoffAmt", 549, 385);
    knob ("pwAmt", 448, 478);
    knob ("lfoWave", 549, 478, "selector");
    // OSCILLATORS
    knob ("osc1Oct", 661, 292, "selector");
    knob ("osc2Oct", 762, 292, "selector");
    knob ("osc2Freq", 762, 385);
    knob ("osc1Wave", 661, 478, "selector");
    knob ("osc2Wave", 762, 478, "selector");
    {
        auto b = std::make_unique<juce::ToggleButton>();
        const auto c = at (661, 385);
        b->setBounds (juce::Rectangle<int> (42, 42).withCentre ({ juce::roundToInt (c.x), juce::roundToInt (c.y) }));
        b->setMouseCursor (juce::MouseCursor::PointingHandCursor);
        buttonAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "sync", *b));
        addAndMakeVisible (*b);
        widgets.push_back (std::move (b));
    }
    // MIXER
    knob ("mix1", 872, 292);
    knob ("mix2", 872, 385);
    knob ("mixN", 872, 478);
    // UTILITIES
    knob ("hpfFreq", 996, 292);
    knob ("att", 996, 430);
    // FILTER
    knob ("cutoff", 1159, 297, "big");
    sw ("kbdTrack", 1159, 392);
    knob ("envAmt", 1106, 478);
    knob ("res", 1208, 478);
    // ENVELOPE
    knob ("attack", 1320, 292);
    knob ("decay", 1320, 385);
    knob ("release", 1320, 478);
    {
        auto s = std::make_unique<juce::Slider> (juce::Slider::LinearVertical, juce::Slider::NoTextBox);
        s->setBounds (box (1392, 300, 1450, 470).toNearestInt());
        s->setPopupDisplayEnabled (true, true, this);
        sliderAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "sustain", *s));
        addAndMakeVisible (*s);
        widgets.push_back (std::move (s));
    }
    // OUTPUT / SPRING REVERB
    knob ("volume", 1532, 292);
    sw ("vcaMode", 1532, 370);
    knob ("reverb", 1532, 478);
    // Réglages globaux (sur la vraie machine : face arrière et réglages cachés), sur le bandeau
    {
        const char* ids[3] = { "fineTune", "bendRange", "osc2Range" };
        for (int i = 0; i < 3; ++i)
        {
            auto& s = knob (ids[i], 0, 0, "small");
            s.setCentrePosition (juce::roundToInt (xReglage (i)), juce::roundToInt (yReglagesBoutons));
            s.getProperties().set ("ink", (juce::int64) noir.getARGB());
        }
        auto b = std::make_unique<juce::ToggleButton>();
        b->getProperties().set ("kind", "led");
        b->setBounds (juce::Rectangle<int> (34, 34).withCentre ({ juce::roundToInt (xReglage (3)), juce::roundToInt (yReglagesBoutons) }));
        b->setMouseCursor (juce::MouseCursor::PointingHandCursor);
        buttonAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "legatoGlide", *b));
        addAndMakeVisible (*b);
        widgets.push_back (std::move (b));
    }
    // Main gauche
    knob ("glide", 305, 678, "glide");
    {
        const juce::Colour cols[] = { vertPlay, bleuHold, jauneTap };
        const char* lits[] = { "arpPlay", "arpHold", nullptr };
        const float xs[] = { 360, 400, 440 };
        for (int i = 0; i < 3; ++i)
        {
            auto b = std::make_unique<ArpButton> (proc, i, cols[i], lits[i]);
            const auto c = at (xs[i], 675);
            b->setBounds (juce::Rectangle<int> (34, 34).withCentre ({ juce::roundToInt (c.x), juce::roundToInt (c.y) }));
            addAndMakeVisible (*b);
            widgets.push_back (std::move (b));
        }
    }
    {
        auto s = std::make_unique<juce::Slider> (juce::Slider::LinearVertical, juce::Slider::NoTextBox);
        s->getProperties().set ("kind", "wheel");
        s->setBounds (box (402, 742, 430, 884).toNearestInt());
        sliderAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "modWheel", *s));
        addAndMakeVisible (*s);
        widgets.push_back (std::move (s));
    }
    pitchWheel.setSliderStyle (juce::Slider::LinearVertical);
    pitchWheel.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    pitchWheel.getProperties().set ("kind", "wheel");
    pitchWheel.setRange (-1.0, 1.0);
    pitchWheel.setValue (0.0, juce::dontSendNotification);
    pitchWheel.setBounds (box (319, 742, 347, 884).toNearestInt());
    pitchWheel.onValueChange = [this] { proc.uiBend = (float) pitchWheel.getValue(); };
    pitchWheel.onDragEnd = [this] { pitchWheel.setValue (0.0); }; // molette à ressort
    addAndMakeVisible (pitchWheel);

    // Clavier 32 touches, fa à do
    keyboard.setAvailableRange (41, 72);
    keyboard.setLowestVisibleKey (41);
    keyboard.setScrollButtonsVisible (false);
    keyboard.setBounds (box (482, 615, 1595, 930).toNearestInt());
    keyboard.setKeyWidth ((float) keyboard.getWidth() / 19.0f);
    // le fond du clavier est ce qu'on voit entre les touches (JUCE le peint de la couleur des
    // touches blanches) ; les touches sont dessinées par ClavierPixel
    keyboard.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour (0xff0c0b0a));
    keyboard.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
    keyboard.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colours::transparentBlack);
    keyboard.setVelocity (0.8f, true);
    keyboard.setOctaveForMiddleC (4);
    // pas de focus clavier : les touches de l'ordinateur restent à l'hôte (son clavier MIDI)
    keyboard.setWantsKeyboardFocus (false);
    addAndMakeVisible (keyboard);

    patch.setBounds (0, 0, width, height);
    addAndMakeVisible (patch);
    setSize (width, height);
}

// Tout le décor est fixe : il est rendu une fois, puis recopié (voir DessinGarde)
void Panel::paint (juce::Graphics& g)
{
    dessinFond.dessiner (g, width, height, [this] (juce::Graphics& gg) { peindreFond (gg); });
}

void Panel::peindreFond (juce::Graphics& g)
{
    g.fillAll (fond);

    // Texte à l'encre du module (noir sur les modules peints, blanc sur le noir), centré sur un point
    // du dessin. Encadré : les sorties, en négatif, comme sur la machine ; le cadre reste dans le module.
    auto text = [&g] (const juce::String& t, float x, float y, float taille, bool boxed = false,
                      juce::Colour col = juce::Colours::transparentBlack, bool dansModule = false)
    {
        const auto ink = col.isTransparent() ? inkAt (x, y) : col;
        const auto c = at (x, y);
        const float caps = std::round (5.0f * unite (taille));
        auto r = juce::Rectangle<float> (std::round (largeur (t, taille)) + 4.0f, caps + 4.0f)
                     .withCentre ({ std::round (c.x), std::round (c.y) });
        const auto m = moduleAt (x, y);
        if ((boxed || dansModule) && ! m.isEmpty())
        {
            if (r.getX() < m.getX() + 3.0f) r.setX (m.getX() + 3.0f);
            if (r.getRight() > m.getRight() - 3.0f) r.setX (m.getRight() - 3.0f - r.getWidth());
        }
        r = r.toNearestInt().toFloat();
        if (boxed)
        {
            g.setColour (ink);
            g.fillRect (r);
            ecrire (g, t, r.getCentreX(), r.getCentreY(), taille, sectionAt (x, y));
        }
        else
            ecrire (g, t, r.getCentreX(), r.getCentreY(), taille, ink);
    };

    // Caisse et panneau supérieur
    {
        const auto r = box (275, 140, 1594, 605).toNearestInt().toFloat();
        g.setColour (bordCaisse);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (noir);
        g.fillRoundedRectangle (r.reduced (2.0f), 2.5f);
    }

    for (auto& sc : secs)
    {
        const auto r = box (sc.x0, sc.y0, sc.x1, sc.y1);
        const auto col = sectionAt (sc.x0 + 1.0f, sc.y0 + 1.0f);
        if (col == noir) cadre (g, r, noir, filetModule);
        else             cadre (g, r, col, col.darker (0.22f));
        text (sc.title, (sc.x0 + sc.x1) * 0.5f, sc.y0 + 12.0f, tTitre);
    }

    // Prises : l'écrou de chacune, son nom en dessous
    const auto prise = garde ("P", [] { return imagePrise(); });
    {
        const auto m = box (968, 186, 1023, 226).toNearestInt().toFloat();   // liaisons du multiple
        g.setColour (blanc);
        g.fillRect (m.getX(), m.getY(), m.getWidth(), px);
        g.fillRect (m.getX(), m.getBottom() - px, m.getWidth(), px);
        g.fillRect (m.getX(), m.getY(), px, m.getHeight());
        g.fillRect (m.getRight() - px, m.getY(), px, m.getHeight());
    }
    for (int j = 0; j < gm::NumJacks; ++j)
    {
        const auto c = jackCentre (j);
        dessinerCentre (g, prise, { std::round (c.x), std::round (c.y) });
        if (*jacks[j].label != 0)
            text (jacks[j].label, jacks[j].x, jacks[j].y + 21.0f, tPetit, gm::kindOf (j) == gm::JackKind::Out, {}, true);
    }
    text ("MULT", 996, 245, tLibelle);
    text ("1", 621, 170, tTitre);
    text ("2", 801, 170, tTitre);
    {
        // le filet entre les deux oscillateurs
        const auto a = at (711, 165), b1 = at (711, 340), b2 = at (711, 430), b3 = at (711, 520);
        g.setColour (noir);
        g.fillRect (std::round (a.x) - 1.0f, std::round (a.y), px, std::round (b1.y - a.y));
        g.fillRect (std::round (b2.x) - 1.0f, std::round (b2.y), px, std::round (b3.y - b2.y));
    }

    // Libellés des boutons
    struct L { const char* t; float x, y; };
    const L labels[] = { { "RATE", 337, 325 }, { "MODE", 337, 397 }, { "DIRECTION", 337, 455 }, { "OCT / SEQ", 337, 512 },
                         { "RATE", 499, 325 }, { "PITCH AMT", 448, 418 }, { "CUTOFF AMT", 549, 418 },
                         { "PULSE WIDTH AMT", 448, 511 }, { "WAVEFORM", 549, 511 },
                         { "OCTAVE", 661, 325 }, { "OCTAVE", 762, 325 }, { "SYNC", 661, 418 }, { "FREQUENCY", 762, 418 },
                         { "WAVEFORM", 661, 511 }, { "WAVEFORM", 762, 511 },
                         { "OSCILLATOR 1", 872, 325 }, { "OSCILLATOR 2", 872, 418 }, { "NOISE", 872, 511 },
                         { "HIGH PASS", 996, 325 }, { "ATTENUATOR", 996, 464 },
                         { "CUTOFF", 1159, 342 }, { "KBD TRACK", 1159, 419 }, { "ENVELOPE AMT", 1106, 511 }, { "RESONANCE", 1208, 511 },
                         { "ATTACK", 1320, 325 }, { "DECAY", 1320, 418 }, { "RELEASE", 1320, 511 }, { "SUSTAIN", 1421, 511 },
                         { "VOLUME", 1532, 325 }, { "VCA MODE", 1532, 397 }, { "MIX", 1532, 511 } };
    for (auto& l : labels) text (l.t, l.x, l.y, tLibelle);

    // Positions des leviers : la gauche et la droite de part et d'autre de l'écrou, le milieu en
    // dessous (en une seule ligne, ORDR FWD/BKWD RNDM ne tient pas dans le bloc ARP/SEQ)
    auto positions = [&] (float x, float yLevier, float yMilieu, const char* gauche, const char* milieu, const char* droite)
    {
        const auto c = at (x, yLevier);
        const float yEcrou = std::round (c.y) + 2.0f;
        ecrire (g, gauche, std::round (c.x) - 19.0f, yEcrou, tPetit, inkAt (x, yLevier), juce::Justification::right);
        ecrire (g, droite, std::round (c.x) + 19.0f, yEcrou, tPetit, inkAt (x, yLevier), juce::Justification::left);
        text (milieu, x, yMilieu, tPetit);
    };
    positions (337, 370, 387, "ARP", "SEQ", "(REC)");
    positions (337, 428, 445, "ORDR", "FWD/BKWD", "RNDM");
    positions (337, 485, 502, "1", "2", "3");
    positions (1159, 392, 409, "1:2", "OFF", "1:1");
    positions (1532, 370, 387, "ENV", "KB RLS", "DRONE");

    // SYNCHRO : notre ajout, sur du scotch, à droite de sa diode
    {
        const juce::String t ("SYNCHRO");
        const float w = largeur (t, 8.0f) + 16.0f, h = std::round (5.0f * unite (8.0f)) + 9.0f;
        const auto r = juce::Rectangle<float> (xDiodeSynchro + 12.0f, zoneSynchro.getCentreY() - h * 0.5f, w, h);
        scotch (g, r, -1.5f, [&] (juce::Graphics& gg, juce::Rectangle<float> rr)
        {
            ecrire (gg, t, rr.getCentreX(), rr.getCentreY(), 8.0f, encreScotch);
        });
    }

    // Repères autour des sélecteurs
    auto around = [&] (float x, float y, std::initializer_list<const char*> ts)
    {
        const int n = (int) ts.size();
        int k = 0;
        for (auto t : ts)
        {
            const float a = selStart + (selEnd - selStart) * (float) k++ / (float) (n - 1);
            const auto pt = at (x, y).getPointOnCircumference (38.0f, a);
            text (t, X0 + pt.x / S, Y0 + pt.y / S, tRepere);
        }
    };
    around (661, 292, { "32'", "16'", "8'", "4'" });
    around (762, 292, { "16'", "8'", "4'", "2'" });
    auto icons = [&] (float x, float y, std::initializer_list<int> kinds)
    {
        const int n = (int) kinds.size();
        int k = 0;
        for (auto kind : kinds)
        {
            const float a = selStart + (selEnd - selStart) * (float) k++ / (float) (n - 1);
            const auto pt = at (x, y).getPointOnCircumference (42.0f, a);
            dessinerCentre (g, imageIcone (kind, inkAt (x, y)), pt);
        }
    };
    icons (661, 478, { 0, 1, 2, 3 });
    icons (762, 478, { 0, 1, 2, 3 });
    icons (549, 478, { 4, 5, 6, 7 });

    // Échelle de la coupure et arcs des réglages bipolaires
    text ("20Hz", 1110, 342, tPetit); text ("200Hz", 1104, 258, tPetit);
    text ("2kHz", 1212, 258, tPetit); text ("20kHz", 1209, 342, tPetit);
    auto bipolar = [&] (float x, float y)
    {
        const auto c = at (x, y);
        dessinerCentre (g, imageArc (21, -1.0f, 1.0f, inkAt (x, y)), { std::round (c.x), std::round (c.y) });
        text ("0", x, y - 48.0f, tRepere);
        text ("-", x - 38.0f, y - 28.0f, tLibelle);
        text ("+", x + 38.0f, y - 28.0f, tLibelle);
    };
    bipolar (762, 385);
    bipolar (996, 430);
    bipolar (1106, 478);
    {
        // la synchro agit sur FREQUENCY ; la coupure suit le clavier
        g.setColour (noir);
        const auto a = at (681, 385), b = at (733, 385);
        g.fillRect (std::round (a.x), std::round (a.y) - 1.0f, std::round (b.x - a.x), px);
        const auto c = at (1159, 349), d = at (1159, 375);
        g.fillRect (std::round (c.x) - 1.0f, std::round (c.y), px, std::round (d.y - c.y));
    }

    // Bandeau du nom, bleu pâle comme sur la machine
    cadre (g, bandeau, bleu, bleu.darker (0.18f));
    float xApresNom = 0.0f;
    {
        // GRAND en lettres pleines, MÈRE en lettres creuses, comme le nom sur la machine :
        // les lettres sont dessinées au pas de 3 pixels, puis agrandies ×2 (un pixel de police = 6)
        const auto grand = lettres (nomGrand, 3, noir, false);
        const auto mere = lettres (fr (nomMere), 3, noir, true);
        const float y = std::round (bandeau.getCentreY() - (9.0f - 2.5f) * 3.0f * px);   // milieu des capitales au milieu du bandeau
        const float x = bandeau.getX() + 14.0f;
        dessiner (g, grand, x, y);
        const float avance = std::round (largeurTexte (silkscreen (24.0f), nomGrand)) * px;
        dessiner (g, mere, x + avance, y);
        xApresNom = x + avance + (float) mere.getWidth() * px;
    }
    {
        const float x = xApresNom + 18.0f;
        ecrire (g, "SEMI-MODULAR", x, bandeau.getCentreY() - 9.0f, 12.8f, noir, juce::Justification::left);
        ecrire (g, "ANALOG SYNTHESIZER", x, bandeau.getCentreY() + 9.0f, 12.8f, noir, juce::Justification::left);
        xApresNom = x + largeur ("ANALOG SYNTHESIZER", 12.8f);
    }
    {
        // la plaque de la collection, sur du scotch, près du nom
        const juce::String t = fr ("ANALOGUE TOUCH · N° 00X · TOUF");
        const float w = largeur (t, 12.0f) + 24.0f, h = std::round (5.0f * unite (12.0f)) + 14.0f;
        const auto r = juce::Rectangle<float> (xApresNom + 24.0f, bandeau.getCentreY() - h * 0.5f, w, h);
        scotch (g, r, -1.2f, [&] (juce::Graphics& gg, juce::Rectangle<float> rr)
        {
            ecrire (gg, t, rr.getCentreX(), rr.getCentreY(), 12.0f, encreScotch);
        });
    }
    {
        // nos quatre réglages : leurs noms sur une bande de scotch, sous les boutons
        const float h = std::round (5.0f * unite (tLibelle)) + 9.0f;
        const float x0 = xReglage (0) - largeur (nomsReglages[0], tLibelle) * 0.5f - 10.0f;
        const float x1 = xReglage (3) + largeur (nomsReglages[3], tLibelle) * 0.5f + 10.0f;
        scotch (g, { x0, yReglagesScotch - h * 0.5f, x1 - x0, h }, 0.6f, [&] (juce::Graphics& gg, juce::Rectangle<float> rr)
        {
            for (int i = 0; i < 4; ++i)
                ecrire (gg, nomsReglages[i], xReglage (i), rr.getCentreY(), tLibelle, encreScotch);
        });
    }

    // Main gauche
    cadre (g, box (275, 625, 470, 917), noir, bordCaisse);
    text ("GLIDE", 305, 711, tLibelle, false, blanc);
    {
        // la bande jaune sous PLAY / HOLD / TAP
        const auto a = at (343, 703), b = at (457, 703);
        const float h = std::round (5.0f * unite (tLibelle)) + 8.0f;
        g.setColour (jaune);
        g.fillRect (juce::Rectangle<float> (std::round (a.x), std::round (a.y - h * 0.5f), std::round (b.x - a.x), h));
    }
    text ("PLAY", 360, 703, tLibelle, false, noir);
    text ("HOLD", 400, 703, tLibelle, false, noir);
    text ("TAP", 440, 703, tLibelle, false, noir);
    text ("(TIE)", 360, 718, tPetit, false, blancPale);
    text ("(REST)", 400, 718, tPetit, false, blancPale);
    text ("(ACCENT)", 440, 718, tPetit, false, blancPale);
    text ("PITCH", 333, 892, tLibelle, false, blanc);
    text ("MOD", 416, 892, tLibelle, false, blanc);
}

//==============================================================================
GrandmereEditor::GrandmereEditor (GrandmereProcessor& p)
    : AudioProcessorEditor (&p), proc (p), panel (p)
{
    // la fenêtre rouvre à la taille qu'on lui a donnée (sauvée avec le projet) ; à lire avant
    // de poser les limites, qui redimensionnent déjà la fenêtre (et donc réécrivent la propriété)
    int w = juce::jlimit (Panel::width / 2, Panel::width * 2, proc.largeurMemorisee (Panel::width));
    // jamais plus haute que l'écran (barre de titre de l'hôte comprise) : sinon le coin pour la
    // redimensionner tombe hors de l'écran
    if (auto* ecran = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        const int hMax = ecran->userArea.getHeight() - 60;
        w = juce::jmax (Panel::width / 2, juce::jmin (w, hMax * Panel::width / Panel::height));
    }
    setLookAndFeel (&look);
    addAndMakeVisible (panel);
    setResizable (true, true);
    setResizeLimits (Panel::width / 2, Panel::height / 2, Panel::width * 2, Panel::height * 2);
    getConstrainer()->setFixedAspectRatio ((double) Panel::width / (double) Panel::height);
    setSize (w, juce::roundToInt ((double) w * Panel::height / Panel::width));
}

GrandmereEditor::~GrandmereEditor() { setLookAndFeel (nullptr); }

void GrandmereEditor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) Panel::width));
    proc.memoriserLargeur (getWidth());
}
