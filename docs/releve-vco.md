# Oscillateur du Voyager : relevé du schéma

> **Décision (2026-12-09)** : les oscillateurs de Grand-mère (le plugin Analogue Touch) sont **ceux du Moog Voyager**. La vraie Grandmother ne sert plus de référence pour l'oscillateur.
> Source : schémas d'usine du Voyager (carte analogique 11-404P, J. Mathews / B. Moog, juillet 2002). VCO 1 en page 22, VCO 2 et 3 en pages 23-24 ; régulateur en page 48. Le PDF « Old School » (2008) ne contient que les façades et les faisceaux.

## Ce que montre la feuille du VCO 1 (lecture du 2026-12-09, à confirmer en SPICE)

### Sommateur et convertisseur exponentiel
- U41 (TL074) additionne les tensions : accord fin RT2 (100 kΩ, 10 tours, ±5 V, via R221 1 MΩ), entrées #206 (R362 162 kΩ 1 %), #203 (R422 1 MΩ), #114 (R258 90,9 kΩ 1 % via RP9 20 kΩ, réglage d'échelle). U41-B : C25 4,7 nF et R222 2,15 kΩ dans sa boucle ; RT1 20 kΩ 10 tours et R224 10 kΩ 1 %.
- Convertisseur sur un **MAT04** (quatre transistors appariés dans une puce) : U45-A dans la boucle de U41-A (référence, #103 via R226 180 kΩ, R225 1 MΩ vers −5 V) ; U45-D, dont le collecteur alimente le condensateur ; U45-B, R223 348 kΩ, U41-C, R229 90,9 kΩ, R228 7,5 kΩ ; U45-C monté en source de courant (diviseur R260 33 kΩ / R259 2,2 kΩ, R220 47 Ω vers −15 V). Le rôle exact de U45-B/C (compensation ? polarisation ?) est **à confirmer**.
- **Pas de transistor chauffé** : c'est le Minimoog qui chauffait sa paire à environ 78 °C. Ici, l'appariement dans une même puce tient lieu de compensation.

### Cœur de l'oscillateur
- **C63 = 3,9 nF au polystyrène**, entre le nœud de rampe et le **+5 V** (découplé par C65 22 µF). Le collecteur du convertisseur tire du courant hors du nœud : la tension **descend** en rampe depuis +5 V.
- U53-A (TL072) en suiveur lit la rampe ; elle part vers la mise en forme et vers le comparateur.
- **Comparateur U53-B** (TL072) : la rampe sur l'entrée −, le seuil sur l'entrée +. Quand la rampe passe sous le seuil, la sortie monte, et une réaction positive (C57 100 pF, R313 4,7 MΩ) la tient haute environ **1 µs** (C57 × RN11-C 10 kΩ) : c'est un monostable.
- Ce bref créneau passe par D36 et ferme l'interrupteur **4066 U54-C**, qui commande à son tour **U54-A, qui court-circuite C63 vers +5 V** : c'est la remise à zéro.
- **Compensation de l'aigu** : pendant chaque remise à zéro, U54-D envoie du +15 V (R312 4,7 kΩ, réglage RP11 10 kΩ) vers C56 1 µF, qui fait la moyenne. Plus la fréquence monte, plus les remises à zéro sont fréquentes, plus le seuil remonte : la rampe raccourcit, ce qui rattrape le temps perdu à chaque remise à zéro. **La justesse dans l'aigu est donc corrigée par le circuit lui-même.**
- Sortie de synchro : D37 → U54-B → #101, avec C69 100 pF ; #102 commande U54-B.

### Mise en forme
- La rampe entre dans un réseau TL074 (U55-A à D), deux 2N3904 (Q40/Q41, avec R345 10 kΩ / C59 10 nF), un **LM13700** (U65-A, entrées en 1 kΩ, couplage C71 220 nF, sortie #151 vers la feuille 2) et un 2N3906 (Q48, piloté par U55-C, qui règle le courant de l'OTA).
- **Commande de forme** (WAVE) : U60-A additionne #224 (bouton), #511, #126, #127 (modulations), puis U41-D l'inverse (R321 / R227 100 kΩ) vers la mise en forme. La forme varie **en continu** (triangle → scie → carré → impulsion étroite).
- Sortie : U55-D → R323 82 kΩ → **C58 220 nF** → U60-B (TL072) → R327 3,3 kΩ → **#105** vers le mixeur (feuilles 14-15).
- **#151 est la sortie audio** : elle part dans le mixeur (feuille 2, U76-A, 13700 en VCA), qui la charge par R408 10 kΩ + R410 100 Ω et l'attaque sur son entrée − (le mixeur inverse le signal). #105 est la copie tamponnée (U60-B) qui part vers les modulations.
- **Tension de forme W** : de −5 à +5 V (MUXCV, « −5V to +5V », carte CPU, CNA MAX542 + échantillonneur LF353), recopiée telle quelle par U60-A puis U41-D.

### Comment chaque forme est fabriquée (lu le 2026-12-09, confirmé en SPICE)
- **Le repli (triangle et scie)** : U55-B (gain 2,458, décalage +17,7 V) tire de W une tension VB qui sature à +13,5 V au-dessus de W ≈ −1,7 V. U55-A sort 1,61 × rampe − 0,475 × VB − 0,7. Q40, en émetteur commun (10 kΩ / 10 kΩ), **replie** ce signal autour de +0,6 V (il sature au-delà) : quand le repli tombe au milieu de la rampe, on obtient un triangle (W = −5 V) ; quand il est repoussé en haut, une scie (W ≈ −1,7 V). Q41 suit, avec **C59 10 nF // R345 10 kΩ** vers −10 V : la chute est ralentie (environ 43 µs de 10 à 90 % en SPICE), c'est la remise à zéro « lente » de la scie. R348 100 kΩ / R350 1 kΩ réduisent ce signal à quelques dizaines de mV, couplés par C71 dans l'OTA U65-A, qui arrondit les pointes (tanh) et sort son courant sur #151.
- **Le dosage** : Q48 (PNP, base à la masse, émetteur sur RN13-A 22 kΩ depuis U55-C) donne à l'OTA Iabc = (−1,2 W + 3,21 − 0,65) / 22 kΩ. Ce courant vaut 0,39 mA à W = −5 V et s'annule au-dessus de W ≈ 2,1 V : le triangle et la scie s'effacent quand on va vers le carré.
- **Le carré et l'impulsion** : U55-D compare la rampe (par R320 3,3 kΩ, hystérésis R322 1 MΩ, environ ±45 mV) à un seuil tiré de W (R293 33 kΩ, RN10-B 100 kΩ vers +5 V, R325 330 kΩ) : seuil ≈ 0,699 W + 1,154 V. L'impulsion apparaît au-dessus de W ≈ −1,65 V, fait un carré vers W ≈ 1,93 V et environ 4 % à W = +5 V. Elle arrive sur #151 par R323 82 kΩ et **C58 220 nF**, ce qui penche les plateaux (passe-haut d'environ 7,8 Hz avec la charge du mixeur).

### Alimentation (page 48)
Le régulateur part de ±15 V : +10 V (référence LM4040 à 10,0 V, U3A, Q1 2SC1846), +5 V, −10 V, −5 V, et +12 V (LM7812). Le transformateur et le redresseur ne figurent pas dans ce PDF.

## La simulation (docs/spice/simvco.py, 2026-12-09)

Cœur et mise en forme au composant près, jusqu'à #151 chargée par le mixeur ; le convertisseur exponentiel est remplacé par une source de courant idéale. Formes à 110 Hz selon W : `docs/schemas/vco-formes-110hz.png`.

| Forme (W) | H2 | H3 | H4 | H5 | H6 | H7 | H8 | Crête à crête |
|---|---|---|---|---|---|---|---|---|
| Triangle (−5 V), 110 Hz | −45 | −20,0 | −49 | −28,8 | −51 | −34,5 | −53 | 2,45 V |
| Triangle idéal | — | −19,1 | — | −28,0 | — | −33,8 | — | |
| Scie (−1,7 V), 110 Hz | −6,7 | −10,3 | −12,8 | −14,8 | −16,4 | −17,7 | −18,9 | 2,32 V |
| Scie (−1,7 V), 3 520 Hz | −7,8 | −13,3 | −18,9 | −25,7 | −35,2 | −37,9 | −34,5 | 2,03 V |
| Scie du plugin (Pekonen), 110 Hz | −8,0 | −11,9 | −14,5 | −16,5 | −18,1 | −19,5 | −20,6 | |
| Scie du plugin (Pekonen), 3 520 Hz | −8,6 | −12,8 | −15,8 | −18,3 | −20,6 | −22,8 | −24,9 | |
| Carré (1,93 V), 110 Hz | −24 | −9,7 | −24 | −14,4 | −25 | −17,7 | −25 | 3,37 V |

(dB sous le fondamental.) Valeur efficace à 110 Hz : triangle 0,714, scie 0,713, carré 1,516, impulsion étroite (W = 4 V, environ 18 %) 1,135.

**Justesse** : de 110 à 3 520 Hz, la fréquence ne glisse que d'environ 3 cents. La compensation de l'aigu (C56) fait son travail ; le reste de l'écart viendra du convertisseur réel, non simulé.

## Ce que ça change pour le plugin

1. **La scie arrondie vient bien de l'oscillateur** (correction de la première lecture, qui craignait un double comptage) : C59 ralentit la chute et l'OTA arrondit la pente. Mais la scie du plugin (modèle de Pekonen) s'écarte du circuit aux deux bouts : **trop sombre dans le grave** (environ 1,5 dB de moins sur chaque harmonique), **trop brillante dans l'aigu** (H5 à −18 dB au lieu de −26 dB à 3,5 kHz). Le circuit est plus proche d'une scie idéale en bas et s'arrondit beaucoup plus en haut, parce que ses 43 µs de chute pèsent de plus en plus lourd à mesure que la période raccourcit.
2. **Le triangle** du Voyager est presque mathématique (moins d'1 dB d'écart sur les impaires, paires à −45 dB) : celui du plugin était déjà juste, les tables ajoutent l'arrondi des pointes dans l'aigu.
3. **Les niveaux** : à scie égale, le carré du Voyager est environ 2 dB plus fort que celui du plugin (6,6 dB au-dessus de la scie en valeur efficace, contre 4,4 dB), ce qui fait saturer le mélangeur un peu plus tôt.
4. **Les quatre positions du sélecteur de Grand-mère** prises sur la commande continue du Voyager : triangle W = −5 V, scie W = −1,7 V, carré W = 1,93 V, impulsion étroite W = 4 V (environ 18 %, donc proche des 16-18 % mesurés sur la vraie Grandmother ; W = +5 V donnerait 4 %, presque muet dans l'aigu).
5. **Mise en œuvre** (version 0.5, `Source/Dsp.h`, `Osc::formeCircuit`, Grand-mère seule ; Reine Mère garde les formes idéales) : triangle et scie lus dans des tables tirées du SPICE, une par octave de 27,5 Hz à 7 040 Hz (`docs/spice/simvco_tables.py` puis `tablesvco.py` → `Source/TablesVco.h`) ; carré et impulsion en PolyBLEP avec le niveau, le rapport cyclique et le penché de C58 du circuit. Le signe est celui d'après le mixeur du Voyager (inverseur). L'ancienne scie arrondie (modèle de Pekonen) et le triangle mathématique sont retirés de Grand-mère.
