# Grand-mère : émuler le Moog Grandmother à partir de ses ancêtres

Papier de recherche qui accompagne le code source de Grand-mère (licence AGPL). Il dit ce que l'on
sait de la machine d'origine, d'où viennent les chiffres du plugin, et où restent les doutes.

---

## Sommaire

1. [Introduction](#1-introduction)
2. [Ce qui fait le son Moog, et comment on l'émule](#2-ce-qui-fait-le-son-moog-et-comment-on-lémule)
3. [Vue d'ensemble de la voix](#3-vue-densemble-de-la-voix)
4. [Les oscillateurs](#4-les-oscillateurs)
5. [Le mélangeur CP3](#5-le-mélangeur-cp3)
6. [Le filtre 904A](#6-le-filtre-904a)
7. [L'enveloppe 911](#7-lenveloppe-911)
8. [Le VCA 902](#8-le-vca-902)
9. [La réverbération à ressort 905](#9-la-réverbération-à-ressort-905)
10. [Utilitaires et modulation](#10-utilitaires-et-modulation)
11. [Mesures au banc](#11-mesures-au-banc)
12. [Ce qui reste à vérifier sur une vraie machine](#12-ce-qui-reste-à-vérifier-sur-une-vraie-machine)
13. [Fichiers fournis avec le dépôt](#13-fichiers-fournis-avec-le-dépôt)
14. [Références](#14-références)

---

## 1. Introduction

### 1.1 Ce qu'est Grand-mère

Grand-mère est un instrument VST3 écrit en C++ avec JUCE. Il reprend le Moog Grandmother (2018) :
un synthétiseur monophonique semi-modulaire, à deux oscillateurs, un mélangeur, un filtre en échelle
de 24 dB par octave, une enveloppe ADSR, un VCA, des utilitaires, un arpégiateur-séquenceur et une
réverbération à ressort, le tout reliable par câbles sur la façade.

Le but n'est pas d'imiter un enregistrement de la machine. C'est de refaire ses circuits, module
par module, à partir de ce qu'on peut lire, calculer et simuler.

### 1.2 Ce qu'on sait de la machine, et ce qu'on ne sait pas

**Moog n'a publié aucun schéma de la Grandmother.** Ce qu'on sait vient de trois sources :

- **la filiation déclarée par le fabricant**, section par section : mélangeur **CP3 « à écrêtage
  asymétrique »**, filtre **904A**, enveloppe **911**, VCA **902**, réverbération **905**
  [déclaration] ([Matrixsynth, annonce de Moog](https://www.matrixsynth.com/2018/05/moog-music-officially-announces-new.html)) ;
- pour les oscillateurs, une réponse de Moog à Sound On Sound : ils sont « basés sur ceux du
  Minimoog **Voyager** » [déclaration] ([SOS](https://www.soundonsound.com/reviews/moog-grandmother)) ;
- **les essais indépendants** de la machine (voir § 1.4 pour les repères), surtout celui de Sound On
  Sound.

Les modules cités sont ceux du système modulaire Moog des années 1960-1970. Leurs schémas existent :
le *Moog Modular System Service Manual* les donne, avec les procédures de réglage. Il est consultable
sur [synthfool.com](https://synthfool.com/docs/Moog/modular/) (fichier
`Moog_Modular_System_Service_Manual.pdf`). Ce papier cite les numéros de dessin ; il ne reproduit ni
le manuel ni aucun extrait scanné.

Ce qu'on **ne sait pas** : comment Moog a adapté ces circuits dans la Grandmother. Les niveaux, les
lois des potentiomètres, les composants retenus, les simplifications. Tout ce qui suit décrit des
ancêtres, puis les choix faits pour passer de l'ancêtre au plugin.

### 1.3 La méthode

Pour chaque module, la même chaîne :

1. **la filiation déclarée** par le fabricant : quel module d'origine ;
2. **le schéma** de ce module dans le manuel de service : la topologie, les valeurs ;
3. **une simulation SPICE** (ngspice 47) du circuit, au transistor près quand c'est utile ; les scripts
   sont fournis avec le dépôt, sous `docs/spice/` ;
4. **le code**, tiré du circuit quand c'est possible, puis **contrôlé face à la simulation** ;
5. **l'écoute** : quand le circuit et la presse ne disent pas la même chose, ou quand deux lectures
   sont possibles, le choix a été fait à l'oreille, en comparant des rendus.

Quand une étape manque (pas de schéma, pas de mesure), le texte le dit.

### 1.4 Repères de fiabilité

| Repère | Sens |
|---|---|
| **[schéma]** | lu sur un schéma d'origine ou dans une procédure de réglage du manuel |
| **[calcul]** | déduit par nous à partir de ce qui est lu |
| **[simulé]** | sorti de ngspice, avec les scripts fournis |
| **[banc]** | mesuré par nous sur un plugin, avec l'outil de mesure fourni |
| **[déclaration]** | affirmation d'un fabricant |
| **[indépendant]** | essai ou mesure par un tiers |
| **[?]** | non vérifié, ou source floue |

### 1.5 Conventions

- Dans le plugin, **1,0 vaut 5 V** : c'est l'unité du mélangeur et des tensions qui circulent dans les
  câbles.
- Le moteur tourne **à 176,4 ou 192 kHz** quelle que soit la fréquence de l'hôte : suréchantillonnage
  ×4 jusqu'à 50 kHz, ×2 jusqu'à 100 kHz, ×1 au-delà. La réverbération seule tourne à la fréquence de
  l'hôte.
- Les modèles de transistors des simulations sont des remplaçants : **2N3904** pour les 2N3392
  d'origine, **2N3906** pour les 2N4058, **1N4148** pour la diode CL-1. Aucun modèle SPICE publié des
  transistors d'origine n'a été trouvé, sauf une carte générique du 2N3392 utilisée par le filtre
  (§ 6.3). Les butées, seuils et gains simulés sont donc des ordres de grandeur.

---

## 2. Ce qui fait le son Moog, et comment on l'émule

### 2.1 L'échelle à transistors (brevet US 3 475 623, 1969)

- Quatre paires de transistors empilées, un condensateur entre chaque paire. La résistance variable,
  c'est la jonction base-émetteur des transistors : le courant qui traverse l'échelle règle la
  coupure, exponentiellement avec la tension de commande.
  ([brevet](https://patents.google.com/patent/US3475623), [till.com](https://till.com/articles/moog/patents.html))
- Fonction de transfert idéale : H(s) = 1/((s+1)⁴ + k). Auto-oscillation à k = 4 ; gain en continu
  1/(1+k), donc **−14 dB de grave à k = 4**. Cette perte de grave est la signature du circuit.
  ([Stinchcombe](https://www.timstinchcombe.co.uk/synth/Moog_ladder_tf.pdf))
- Chaque paire n'est linéaire que sur ±20 mV environ : **chaque étage sature**, pas seulement
  l'entrée. Modèle physique : dVᵢ/dt = (I/2C)·[tanh(Vᵢ₋₁/2V_T) − tanh(Vᵢ/2V_T)], le premier étage
  recevant tanh((V_entrée + k·V_sortie)/2V_T).
  ([D'Angelo & Välimäki 2014](https://aaltodoc.aalto.fi/server/api/core/bitstreams/7ebb6719-8c32-4e23-97ce-b6ebac589990/content))

### 2.2 Un cousin bien documenté : le Minimoog Model D

Le Model D n'est pas un ancêtre déclaré de la Grandmother, mais son manuel de service est public et
éclaire les mêmes circuits. ([manuel de service du Minimoog](http://www.synthfool.com/docs/Moog/minimoog/Minimoog_Service_Manual.pdf))

- Échelle : 4 paires TIS97, **4 × 68 nF**, paire d'attaque Q29/Q30 appairée, convertisseur
  exponentiel TIS93/TIS92 appairé à ±3 mV [schéma].
- **L'entrée et la contre-réaction se soustraient dans la paire d'attaque elle-même** : l'audio entre
  sur une base, la résonance sur l'autre. Les deux passent donc par la même saturation [schéma].
- Sortie couplée par 0,22 µF dans 47 kΩ : passe-haut vers 15 Hz ; entrée du VCA : 0,33 µF / 82 kΩ,
  environ 6 Hz [calcul].
- **Mélangeur passif** : potentiomètre 25 kΩ puis 33 kΩ par source, vers le nœud d'entrée du filtre.
  Les niveaux du mélangeur fixent directement l'attaque de l'échelle, d'où la saturation « au-delà
  de 5 » [calcul].
- Oscillateurs des cartes tardives : intégrateur TL081, paire exponentielle µA726 **chauffée à
  78,4 °C** contre la dérive, remise à zéro par transistor à effet de champ (impulsion d'environ
  0,5 µs) [schéma].
- Spécifications d'usine : stabilité à court terme meilleure que 0,25 %, coupure de 40 Hz à 20 kHz,
  attaque et déclin de 10 ms à 10 s [schéma].
- Le rebouclage sortie → entrée externe sature le mélangeur et l'entrée de l'échelle ; la réédition
  2016 le câble d'origine quand l'entrée externe est libre
  ([Synthtopia](https://synthtopia.com/?p=72666)).
- En auto-oscillation, l'amplitude **s'effondre vers le grave** sur un vrai Minimoog [indépendant]
  ([SOS](https://www.soundonsound.com/reviews/gforce-minimonsta)).

Memorymoog : oscillateurs CEM3340, échelle discrète par voix ; aucun schéma de carte voix trouvé [?].

### 2.3 Les méthodes d'émulation

| Méthode | Ce qu'elle capte | Limite |
|---|---|---|
| Stilson & Smith 1996 | la réponse linéaire | un retard dans la boucle, rien de non linéaire |
| Huovilainen 2004 | tanh à chaque étage, la coupure qui baisse à fort niveau, l'auto-oscillation bornée | un retard d'un demi-échantillon à compenser ; suréchantillonnage nécessaire |
| Zavalishin (TPT, boucle sans retard) | boucle résolue exactement ; saturation par étage possible | il faut résoudre une équation implicite |
| D'Angelo & Välimäki 2013-2014 | même physique que Huovilainen, coupure et résonance découplées, boucle sans retard sans itérer | un peu plus coûteux |
| Hélie (séries de Volterra) | faible non-linéarité, très précis | diverge quand ça sature fort |
| Circuit complet (méthode nodale DK, filtres d'ondes, port-hamiltonien) | tout le circuit au composant | coût élevé ; pour l'échelle idéale, n'apporte presque rien de plus que « 1 + 4 tanh » |

Sources : [Huovilainen](https://dafx.de/paper-archive/2004/P_061.PDF),
[Zavalishin](https://www.discodsp.net/VAFilterDesign_2.1.2.pdf),
[D'Angelo & Välimäki](https://aaltodoc.aalto.fi/server/api/core/bitstreams/7ebb6719-8c32-4e23-97ce-b6ebac589990/content),
[Yeh](https://ccrma.stanford.edu/~dtyeh/papers/yeh10_taslp.pdf),
[Holters & Zölzer](https://new.eurasip.org/Proceedings/Eusipco/Eusipco2015/papers/1570103545.pdf),
[Simper, ADC 2020](https://cytomic.com/files/dsp/adc-2020-andrew-simper-circuit-to-code-slides.pdf).

**L'article le plus proche de notre démarche** : Oyama, DAFx 2026, compare des modèles d'échelle à
une simulation SPICE du circuit. Tous ont la même réponse linéaire à 0,2 dB près. Mais un modèle qui ne
sature qu'aux bords de la boucle se trompe de **427 cents** sur le glissement de la coupure à fort
niveau, contre une vingtaine de cents pour un modèle saturé à chaque étage, et d'un facteur 5 sur les
harmoniques. Si l'on ne peut saturer que quelques étages, mieux vaut garder les premiers.
([article](https://www.dafx.de/paper-archive/2026/papers/DAFx26_paper_29.pdf),
[banc d'essai ouvert](https://github.com/oyama/ladder-filter-testbench))
La première échelle de Grand-mère était justement de ce type (saturée aux bords) ; elle a été
remplacée (§ 6.4).

Autres repères :
- **Diva (u-he)** : pas un SPICE complet. Circuit réduit à « deux nœuds », intégration numérique,
  non-linéarités ajoutées puis réglées à l'oreille
  ([Urs Heckmann, KVR](https://www.kvraudio.com/forum/viewtopic.php?p=4770964)).
- **Repliement** : pour une boucle à cinq tanh, suréchantillonner reste le choix pragmatique ; Simper
  le recommande plutôt que de monter l'ordre de la méthode d'intégration.
- **Dent de scie Moog** : mesurée sur un Voyager, rampe courbée, remise à zéro de durée finie
  ([Pekonen et al. 2011](https://link.springer.com/article/10.1155/2011/785103)). Voir § 4.
- **Dérive** : sur du vrai matériel, c'est du bruit (marche aléatoire, bruit blanc, ronflement
  secteur), pas une ondulation lente et régulière
  ([synth-diy](https://synth-diy.org/pipermail/synth-diy/2013-June/143632.html)).

### 2.4 Ce que publient les fabricants

**Arturia**

- **TAE** (depuis 2003-2004) [déclaration] : oscillateurs sans repliement, formes d'onde déformées
  comme par les condensateurs, instabilité reproduite, « modélisation des composants du filtre »,
  écrêtage doux par limitation de courant « particulièrement sur les synthés de Bob Moog ». Aucun
  livre blanc, aucun brevet d'émulation, aucun article.
  ([page TAE](https://www.arturia.com/technology/tae),
  [manuel Mini V 2.6](https://downloads.arturia.com/products/mini-v/manual/MiniV_Manual_2_6_0_EN.pdf))
- **Stefano D'Angelo**, coauteur des modèles de référence de l'échelle (2013-2014), était ingénieur
  DSP chez Arturia lors de la refonte du filtre de Mini V3 (2016)
  ([SOS](https://www.soundonsound.com/news/arturia-release-free-minimoog-style-filter-plug)). Son
  portfolio le confirme [déclaration] : pour « Filter MINI and Mini V filter (2016) », il décrit un
  modèle d'échelle tiré de ses propres travaux ([dangelo.audio](https://dangelo.audio/portfolio)).
  Notre banc va dans le même sens : Mini V4 montre le glissement de coupure d'une échelle saturée à
  chaque étage (§ 11).
- **Mini V4** (2023) : moteur « reconstruit autour des non-linéarités » ; réglages Vintage (« usure et
  désaccord »), Drive, Feedback (le rebouclage du Minimoog en bouton), et **compensation de grave**,
  un écart voulu avec la machine [déclaration].
- **Memory V** (mai 2026) : « modélisation TAE au composant » ; Vintage global et **Dispersion par
  voix** sur sept paramètres [déclaration]. Gordon Reid, face à un vrai Memorymoog, distinguait les
  deux par les différences entre voix jusqu'à mettre Vintage et Dispersion vers 75 % [indépendant]
  ([SOS](https://www.soundonsound.com/reviews/arturia-memory-v)).
- **Modular V3** : 921A/B, 904A/B/C, VCA à écrêtage doux par limitation de courant [déclaration]
  ([manuel](https://www.arturia.com/api/download/products/modular-v/manual/Modular_V_Manual_3_0_0_EN.pdf)).
- **Minimoog V face au vrai** (Reid, 2005) [indépendant] : dents de scie quasi identiques ; mais
  interaction entre oscillateurs dans le mélangeur passif absente, résonance différente, clic
  d'enveloppe absent, relance depuis le niveau courant non reproduite. Une bonne liste de contrôle
  pour toute émulation ([SOS](https://www.soundonsound.com/node/4914469)).

**Moog**

- **Appli Model D** (2018, Geert Bevin) : partir de la réédition 2016, mesurer composants, oscilloscope
  et spectres, puis comparer longuement à l'oreille. Le rebouclage pose problème en numérique (latence
  des blocs) : ils l'approchent par un chemin parallèle qui imite la saturation et l'épaississement
  [déclaration] ([Synthtopia](https://www.synthtopia.com/?p=94833)).
- **Moogerfooger logiciels** (2022) : aucune déclaration « au composant » ; Drive ajouté partout,
  bruit interne modélisé à −100 dB ; la MF-101S garde le 2/4 pôles et ajoute un réglage de vitesse du
  suiveur d'enveloppe ([SOS](https://www.soundonsound.com/reviews/moog-moogerfooger-plug-ins)).
- **Mariana** (2023) : « pas une échelle Moog traditionnelle », aucune perte de grave [indépendant]
  ([MusicTech](https://musictech.com/reviews/plug-ins/moog-mariana-review-synth-plugin/)).
- Aucun brevet Moog sur l'émulation numérique.

**Idle Foundry**

- Le **CA-72**, émulation libre du Model D ([dépôt public](https://github.com/idlefoundry/ca-72)),
  calcule son échelle à partir des équations du circuit : courants de base, chutes série, tassement
  du gain à fort courant. C'est le modèle que suit l'échelle actuelle de Grand-mère (§ 6.3). Leur
  enveloppe de Model D vise **1,40 fois** sa crête (amplitude) et **1,82 fois** (filtre) [indépendant].

Les noms de paramètres que ces plugins exposent à l'hôte suffisent souvent à dire leurs choix
d'interprétation : Vintage, Dispersion, compensation de grave, limitation de résonance, Feedback.

---

## 3. Vue d'ensemble de la voix

Le trajet du signal, tel que le code le calcule à chaque échantillon interne
(`Source/PluginProcessor.cpp`, `renderVoice`) :

```
oscillateurs 1 et 2 + bruit ──► mélangeur CP3 ──► filtre 904A ──► VCA 902 ──┬──► sec ──┐
                                                       ▲             ▲      └──► ressort 905 (à la fréquence de l'hôte)
                                              enveloppe 911 ─────────┘                 │
                                                                     fondu sec/mouillé, inversion de phase, sortie
```

- Les câbles transportent des tensions, en volts, avec un échantillon de retard. Une prise branchée
  remplace la source précâblée. Des rails à ±50 V empêchent une boucle de patch de partir à l'infini.
- Un souffle de fond à −80 dB est ajouté à l'entrée du filtre : il suffit à amorcer l'auto-oscillation,
  comme en analogique.
- Le suréchantillonnage utilise les filtres de demi-bande polyphasés (IIR) de JUCE. Leur retard est
  annoncé à l'hôte.
- En sortie, un passe-haut à 10 Hz retire la composante continue.

---

## 4. Les oscillateurs

### 4.1 Ce que disent les sources

- Moog : oscillateurs « basés sur ceux du Voyager » [déclaration]. Le schéma du Voyager n'a pas été
  consulté pour ce travail.
- Sound On Sound mesure l'impulsion étroite à **environ 16 % (oscillateur 1) et 18 % (oscillateur 2)**,
  et non 25 % comme l'annonce le manuel d'utilisation [indépendant].
- **La scie Moog n'est pas une rampe droite.** Pekonen, Lazzarini, Timoney, Kleimola et Välimäki
  (EURASIP JASP, 2011) ont relevé 47 scies d'un Voyager, de 86 Hz à 8,3 kHz : la montée est courbée et
  la remise à zéro dure une fraction de la période [indépendant]. C'est, à notre connaissance, la
  seule mesure publiée d'une scie de cette famille d'oscillateurs.
  Leur modèle par distorsion de phase : y = −cos φ, avec φ qui va de 0 à π pendant la fraction P de la
  période, puis de π à 2π pendant le reste, et
  **P = 0,9924 − 2,151·10⁻⁵ · f0**. L'ajustement vaut sous 4 kHz ; au-dessus, la remise à zéro plus
  lente limite le repliement, ce que les auteurs ont voulu.

### 4.2 Ce que fait le plugin

`Source/Dsp.h`, structure `Osc` : accumulateur de phase.

- **Scie « arrondie »** d'après Pekonen et al. : montée en demi-cosinus, remise à zéro de durée finie,
  P calculé à chaque échantillon pour la fréquence jouée (borné entre 0,6 et 0,9924). Pas de
  correction PolyBLEP sur cette forme : la remise à zéro est déjà une pente finie. Sa durée vaut
  (1 − P) de la période : environ 100 µs à 100 Hz, 29 µs à 1 kHz, soit 17 et 5 échantillons à
  176,4 kHz [calcul].
- **Même crête qu'avant** : 10 V crête à crête. La forme plus ronde porte plus d'énergie, donc le
  mélangeur sature un peu plus tôt qu'avec une scie droite.
- **Carré et impulsion** : tirés de la scie par un comparateur sur la vraie machine, ils gardent des
  fronts francs, corrigés en PolyBLEP. Impulsion étroite à **17 %**, entre les deux mesures de SOS.
  La largeur modulée est bornée entre 3 et 97 %. La composante continue est retirée.
- **Triangle** : idéal et symétrique, inchangé faute de mesure.
- **Synchronisation** : quand l'oscillateur 1 boucle, la phase de l'oscillateur 2 est remise au point
  fractionnaire correspondant. Le saut n'est pas corrigé contre le repliement ; seul le
  suréchantillonnage ×4 le limite.
- **Dérive** : chaque oscillateur reçoit une dérive de ±3 cents au plus (0,03 demi-ton), qui glisse
  doucement (constante de 0,8 s) vers une nouvelle cible tirée au hasard toutes les 0,4 s.
- **Modulation de fréquence linéaire** de l'oscillateur 2 : l'entrée est couplée en alternatif
  (passe-haut à 2 Hz).

### 4.3 Écarts et incertitudes

- La scie de Pekonen vient d'un Voyager. Que la Grandmother ait la même reste une déduction de la
  déclaration de Moog [?].
- Le niveau de 10 V crête à crête est repris tel quel ; le manuel de service du système modulaire ne
  donne pas le niveau des oscillateurs [?].
- Le triangle réel est peut-être asymétrique ou arrondi : on ne sait pas comment le Voyager le
  fabrique. À mesurer.
- La dérive du plugin est un bruit lissé, plus proche d'une marche aléatoire que d'une sinusoïde,
  mais sans bruit blanc ni ronflement secteur. Son amplitude n'est tirée d'aucune mesure.
- La synchronisation sans correction est le principal point ouvert des oscillateurs.

---

## 5. Le mélangeur CP3

### 5.1 Ce que dit la source

**Deux mélangeurs dans le manuel.** Le manuel de service en contient deux :

| Module | Dessin | Page du manuel |
|---|---|---|
| Panneau **modèle 3**, mélangeur à transistors discrets | 993-042644, figure 2 | 2 |
| Panneau **3A**, même fonction avec un double ampli op 1458 | 993-042239, figure 3 | 3 |

Le « CP3 » cité par Moog est selon toute vraisemblance le mélangeur à transistors du panneau
modèle 3 ; le 3A en est la version à amplis op [calcul]. C'est le premier qui peut expliquer un
écrêtage asymétrique ; le second ne le peut pas (§ 5.3).

**Le panneau modèle 3** [schéma] :

- **Entrées** : quatre prises, chacune sur un potentiomètre de 25 kΩ (loi non indiquée), curseur vers
  une résistance de **22 kΩ**, puis le nœud de sommation commun.
- **Premier étage** : paire différentielle NPN **2N3392**. Une base sur le nœud de sommation, l'autre
  à la masse. Émetteurs reliés, **6,8 kΩ** vers **−6 V**. Charges de collecteur : **15 kΩ** vers
  **+12 V** de chaque côté.
- **Deuxième étage** : paire différentielle PNP **2N4058**, bases sur les deux collecteurs du premier
  étage. Émetteurs reliés, alimentés par **200 Ω** en série avec un ajustable de **100 Ω** (MINUS
  OFFSET TRIM) depuis +12 V. Pas de source de courant : une simple résistance.
- **Charges de sortie** : **560 Ω vers −6 V** sur chaque collecteur PNP.
- **Contre-réaction** : **47 kΩ** d'un collecteur PNP vers le nœud de sommation. Gain nominal
  47/22 = **2,14**, inverseur sur cette sortie.
- **Nœud de sommation** : 0,0033 µF à demeure, **1,0 µF** de plus par l'interrupteur CLICK FILTER.
- **Sorties** : chaque collecteur passe par 100 Ω vers un potentiomètre double de 10 kΩ (MASTER GAIN).
  Une sortie « + » (côté contre-réaction), une sortie « − ». Un 0,01 µF vers la masse sur deux prises.
- Alimentation : +12 V et −6 V.

**Confirmation indépendante** : la page DIY « Moog CP3 mixer DIY » de
[neoretro](https://neoretro.jimdofree.com) donne une implantation annotée « version CP3 » identique,
valeur pour valeur, au panneau modèle 3 : 4 × 22 kΩ, potentiomètres d'entrée 25 kΩ linéaires,
2 × 15 kΩ, 6,8 kΩ, 200 Ω + ajustable de 100 Ω, 2 × 560 Ω, 47 kΩ, 3,3 nF, 1 µF par interrupteur,
MASTER GAIN double 10 kΩ linéaire, régulateur 79L06 pour le −6 V, paires appairées [indépendant].
La même page décrit une variante « model 15 », adaptée aux oscillateurs 921 (sortie d'environ 1,5 V
selon l'auteur) : charges de 680 Ω, queue de 220 Ω + ajustable, 220 Ω en série vers les sorties, et un
réglage de décalage vers le nœud.

### 5.2 Ce que la simulation montre

Script : `docs/spice/simcp3.py`. L'ajustable est réglé pour mettre la sortie « − » à 0 V.

**Point de repos** [calcul, simulé] : la contre-réaction tient la sortie « + » vers 0 V. Mettre la
sortie « − » à 0 V demande environ 10,7 mA par transistor PNP (6 V sur 560 Ω), soit 21,8 mA au
total : la résistance de queue dépend donc des transistors réels.

**Gain** [simulé] : −2,08 (6,3 dB) sur la sortie « + », un peu sous 2,14 car le gain de boucle n'est
que d'environ 35. Le nœud de sommation bouge de 7 mV crête à crête pour 2 V crête en sortie.

**Écrêtage asymétrique de la sortie « + », chaque côté pour une raison différente** [calcul, simulé] :

| Côté | Cause | Butée |
|---|---|---|
| Vers le bas | le PNP de sortie se bloque ; reste le diviseur 560 Ω vers −6 V | **−5,6 V** à vide, −5,2 V sous 10 kΩ de charge |
| Vers le haut | le PNP de sortie sature contre son émetteur, qui baisse quand le courant monte dans la queue | **+5,4 à +6,9 V** selon la résistance de queue |

Avec la queue qui met la sortie « − » à 0 V (201 Ω) : **+6,89 / −5,57 V**, rapport 1,24. À 250 Ω :
+6,10 / −5,57 V, rapport 1,10. À 300 Ω : +5,39 / −5,57 V, rapport 0,97 [simulé]. Le rapport n'est donc
pas une constante du circuit : il dépend du gain en courant des 2N4058 réels, à travers le réglage de
l'ajustable. Il reste entre 1,0 et 1,25 environ. Le côté bas, lui, est stable et dur.

**Forme du coude** [simulé] : le mélangeur est **linéaire jusqu'à la butée**, puis l'écrêtage est
presque franc.
- Côté bas : 0,00 dB d'écart à la droite jusqu'à 98 % de la butée.
- Côté haut : −0,06 à −0,18 dB entre 80 et 98 % (queue à 201 Ω), −0,2 à −0,3 dB (250 Ω).
- Sous l'écrêtage, presque aucune distorsion : à 2 V crête en entrée (4,3 V en sortie, 77 % de la
  butée), H2 à −66 dB, H3 à −74 dB.
- Dès l'écrêtage, H2 apparaît fort : à 4 V crête en entrée, H2 −27 dB et H3 −20 dB (201 Ω) ; à 6 V,
  H2 −28 à −38 dB et H3 −12 à −13 dB selon la queue.

**La sortie « − » est sale même sans écrêter** [simulé] : H2 à −54 dB pour 0,1 V crête en entrée,
−34 dB pour 1 V, −28 dB pour 2 V, et des crêtes déjà inégales (+2,02 / −2,20 V pour 1 V). La queue PNP
étant une résistance, son courant varie avec le signal, et seule la sortie « + » est corrigée par la
contre-réaction [calcul].

**Une voie forte écrase les autres, mais seulement en écrêtant** [simulé] : une voie faible à 1 kHz
(0,2 V crête) garde exactement son niveau tant que la voie forte (100 Hz) n'écrête pas. Elle perd
1,4 dB quand la voie forte est à 3 V crête, 5,4 dB à 4 V, 8,8 dB à 6 V, 14,1 dB à 10 V. C'est le
« nœud commun » relevé par les essais de la Grandmother : monter une entrée écrase les autres
[indépendant].

**Filtre anti-clic** [simulé] : −0,7 dB à 1 kHz, −4,3 dB à 3 kHz. Un passe-bas vers 2 kHz, pensé pour
adoucir des tensions de commande.

**Loi des boutons d'entrée** [calcul] : un potentiomètre de 25 kΩ dont le curseur attaque 22 kΩ vers
une masse virtuelle est chargé. À mi-course, le gain est 2,2 dB sous une loi linéaire (−8,2 dB au lieu
de −6,0) ; au quart, −13,7 au lieu de −12,0 ; aux trois quarts, −4,2 au lieu de −2,5.

**MASTER GAIN** [calcul] : le 0,01 µF des prises forme un passe-bas avec l'impédance du curseur :
vers 27 kHz à fond, vers 6 kHz à mi-course. Propre au panneau ; rien ne dit que la Grandmother l'ait.

**Variante « model 15 »** [simulé, `simcp3.py` modifié] : gain −2,06, butées +6,69 / −5,43 V, coude
toujours franc, voie faible qui perd 1,5 / 5,5 / 8,9 / 14,1 dB pour une voie forte à 3 / 4 / 6 / 10 V
crête. Les deux versions se comportent pareil.

**Recoupement, sans valeur de preuve** [calcul] : avec une source de 10 V crête à crête (le manuel ne
donne pas ce niveau), la loi chargée et le gain de 2,14, l'écrêtage commence vers 6,6 sur 10, soit
entre 13 h et 14 h sur un bouton de 300°. Les essais de la Grandmother placent la distorsion du
mélangeur « au-delà de midi » [indépendant].

### 5.3 Le panneau 3A, et pourquoi ce n'est pas lui

[schéma] Premier demi-1458 en sommateur inverseur : quatre entrées par 25 kΩ linéaire puis 22 kΩ,
contre-réaction 44 kΩ, gain −2. Potentiomètre de niveau de 5 kΩ en sortie ; second demi-1458 inverseur
de gain −1 (une résistance sans valeur imprimée, 22 kΩ d'après la résistance de compensation de
11 kΩ [calcul]). Diodes 1N4004 vers ±15 V, qui ne conduisent qu'au-delà de ±15,6 V. Alimentation ±15 V.

Rien d'asymétrique : tout l'écrêtage se fait dans le premier 1458, à son excursion de sortie (de
l'ordre de ±13 V sur ±15 V, d'après la fiche du 741/1458, non vérifiée ici [?]). Ce circuit ne peut pas
produire l'« écrêtage asymétrique » annoncé par Moog. Il n'a pas été simulé (pas de modèle du 1458).

### 5.4 Ce que fait le plugin

`Source/PluginProcessor.cpp`, après la somme des trois sources :

- **Gain par voie de 0 à 2,2**, presque le 2,14 du schéma. Les trois sources sont **sommées avant
  l'écrêtage**, comme sur le nœud commun du CP3.
- **Écrêteur à deux butées** : linéaire jusqu'à **90 %** de la butée, puis un raccord parabolique qui
  rejoint la butée franche à 110 % de l'entrée correspondante. Butées **+6,5 V** (1,30) et **−5,6 V**
  (1,12), rapport 1,16, dans la fourchette simulée.

Historique : la première version utilisait une tanh symétrique, qui comprimait bien avant la butée
(−0,8 dB et H3 à −33 dB à mi-limite). En rendus comparés, le passage au CP3 ajoute environ 0,8 dB
efficace sur le réglage de départ, parce que rien ne comprime plus avant la butée.

### 5.5 Écarts et incertitudes

- **Polarité de l'asymétrie.** Le plugin ne retourne pas le signal : la butée haute (+6,5 V) touche
  les crêtes positives de la somme. Sur la sortie « + » du CP3, l'étage inverse, et la butée la plus
  éloignée correspond aux crêtes négatives de l'entrée. On ne sait pas quelle sortie, ni quelle
  polarité, la Grandmother a reprise. Pour une scie, peu importe ; pour une impulsion étroite, le côté
  qui écrête le premier change.
- **Loi des boutons** : linéaire dans le plugin, chargée sur le CP3 (−2,2 dB à mi-course).
- **Légère compression côté haut** avant la butée : non reproduite (le plugin est exactement linéaire
  jusqu'à 90 %).
- **Sortie « − »**, filtre anti-clic, passe-bas du MASTER GAIN : non reproduits, faute de savoir si la
  Grandmother les a.

---

## 6. Le filtre 904A

### 6.1 Ce que dit la source

Schéma : 904A, dessin R. A. Moog n° 1149 ; dans le manuel de service, dessin 993-041805, figure 11,
page 13. Une image du schéma circule aussi sur
[synthfool.com](http://www.synthfool.com/docs/Moog/modular/moog_904a.gif).

[schéma]
- Transistors 2N3392 / 2N4058, alimentation +12 / −6 V.
- Paire d'attaque Q7/Q8, **R45 = 47 Ω** entre émetteurs ; quatre étages de paires Q9 à Q16 ;
  chaîne de polarisation des bases **680 / 220 / 220 / 220 / 68 Ω** depuis +12 V.
- Commutateur de gamme qui change les quatre condensateurs : **1,2 / 0,3 / 0,075 µF**.
- Tampon de sortie couplé par **10 µF sur 680 Ω** : un passe-haut vers **23 Hz** [calcul], placé
  **dans la boucle** de résonance.
- **La « Regeneration » est un potentiomètre en fondu enchaîné** entre l'entrée et la
  contre-réaction : monter la résonance baisse aussi l'entrée. Différent du Minimoog.

Le clone Synthtech E490 relève : auto-oscillation dès 72 Hz en bas, creux et bosse dans le médium dus
aux déphasages de la boucle, résonance qui baisse quand le signal monte, distorsion à partir de
±3,8 V crête à crête en entrée [indépendant] ([manuel E490](https://synthtech.com/docs/E490_manual.pdf)).

Variantes : 904B, passe-haut 4 étages sans résonance ; 904C, couple les deux en passe-bande ou
réjecteur.

Sur la Grandmother [indépendant, SOS] : coupure de 10 Hz à 20 kHz, résonance tenue sur toute la plage,
grave qui baisse avec la résonance, auto-oscillation juste sur tout le clavier.

### 6.2 Ce que la simulation montre

Script : `docs/spice/sim904a.py`.

Au transistor près : paire d'attaque, quatre étages, chaîne de polarisation, condensateurs de
0,075 µF. Décrits par leur effet : la source de courant (qui fixe la coupure,
fc = I / (8π·C·V_T)), le tampon d'entrée (gain **0,071**, estimé d'après les résistances du schéma),
le tampon de sortie (gain choisi pour que k atteigne 5 au maximum) avec son vrai couplage
10 µF / 680 Ω, et la régénération en fondu. Le script utilise le modèle 2N3904. « Écarts réels » :
+5 % de courant de saturation sur un transistor d'attaque, condensateurs à ±2 %.

[simulé]
- **Perte de grave avec le fondu** : −25 dB entre régénération nulle et k = 3,8, contre −14 dB pour une
  échelle seule. Le fondu double la perte. Aucun plugin mesuré ne le reproduit.
- **Saturation** : loi cubique (comme une tanh) au départ ; H3 à −57 dB pour 0,25 V, −32 dB pour 1 V,
  −17 dB pour 2 V, puis compression franche. Cela tombe sur le seuil du clone E490 (±1,9 V crête), ce
  qui valide le gain d'entrée estimé.
- **Harmoniques paires** : aucune si tout est parfait ; avec les écarts réels, H2 entre −45 et −65 dB
  en saturation, −46 dB en auto-oscillation.
- **Le pic de résonance glisse fortement avec le niveau** (k = 2,3, coupure nominale 1 kHz) : 850 Hz à
  0,05 V, 650 Hz à 1 V, vers 374 Hz à 3 V. Soit environ −470 cents à niveau normal de modulaire, et
  environ −1 400 cents à 3 V [calcul].
  *Correction d'une première lecture : un pic « à 500 Hz pour 3 V » avait été relevé ; il tombait au
  bord de la grille de recherche.*
- **Auto-oscillation** : 961 Hz pour 1 kHz nominal (un peu bas, comme le note Stinchcombe), H3 à
  −54 dB. **Elle meurt dans le grave**, sous 200 Hz environ dans ce modèle (72 Hz relevés sur l'E490) :
  le passe-haut de couplage dans la boucle coûte du gain et de la phase.

### 6.3 Ce que fait le plugin

`Source/Dsp.h`, structure `Ladder`. L'échelle est **tirée du circuit**, à la manière de celle du
CA-72 d'Idle Foundry.

**Les équations.** D'après la loi exponentielle des transistors et le bilan des courants à chaque
nœud, la tension x_k aux bornes du condensateur k suit

    2 C_k · dx_k/dt = E_k · (γ_(k−1) · u_(k−1) − u_k),     u_k = tanh(x_k / 2V_T,k)

où E_k est le courant de l'étage k : celui de l'étage du dessous, diminué de ses courants de base.
La paire d'attaque voit D = GIN · entrée − k · sortie, derrière ses chutes série (R45, résistance
d'émetteur, et résistance de base face aux courants de base) : D / 2V_T = z + β·tanh z, et u_0 = tanh z.

**Ce que ça apporte par rapport à une échelle de tanh** :
- l'attaque réelle : 1 V en entrée met la paire d'attaque à 1,4 fois 2V_T. Saturation franche,
  cinquième harmonique, résonance qui « respire » avec le niveau ;
- un accord qui dépend du courant : chaque étage perd ses courants de base, le gain des transistors
  se tasse à fort courant (paramètre IKF), les jonctions ajoutent leurs capacités ;
- la paire d'attaque qui se linéarise dans l'aigu (R45) : la résonance y baisse.

**Le transistor** : modèle de Gummel-Poon, paire équilibrée. Carte du **2N3392** d'origine : gain
d'après la fiche du MPS3392 (hFE de 150 à 300 à 2 mA, Cob ≤ 3,5 pF), valeurs génériques ailleurs
(carte Q2N3392 d'une bibliothèque SPICE). La carte du 2N3904 de `sim904a.py` est aussi dans le code,
pour le contrôle.

**Le calcul** : les grandeurs de polarisation ne dépendent que du courant de coupure. Elles sont
calculées une fois, dans une table indexée par la coupure (8 points par octave, interpolés). La boucle
est résolue **sans retard** : intégration trapézoïdale (TPT), **Newton** sur les cinq inconnues
(z, x1 à x4), deux itérations par échantillon. Le jacobien est bidiagonal plus la contre-réaction ; il
se ramène à une équation à une inconnue. Le tout à la fréquence interne (176,4 à 192 kHz). Au-delà de
0,4 fois cette fréquence (77 kHz à 192 kHz), la coupure est bornée : la boucle saturée se mettrait à
sonner à la fréquence de Nyquist.

**Réglages et imperfections** :
- **le 904A seul**, avec le **couplage du circuit à 23 Hz**, dans la boucle et en sortie ;
- condensateurs à **±2 %** (+2 / −1,5 / +1 / −2 %) et paire d'attaque décalée (**Is de Q7 +5 %**),
  les écarts du SPICE : d'où les harmoniques paires ;
- résonance de 0 à **k = 4,6** (k = régénération × GIN × GOUT) ; auto-oscillation à k = 4 en théorie ;
- un réglage « d'usine » de **×1,0172** sur la coupure : à résonance maximale, l'auto-oscillation
  tombait 30 cents sous la coupure demandée vers 1 kHz (courants de base, saturation, couplage) ;
- **un seul écart volontaire au 904A** : pas de fondu à l'entrée. La régénération s'ajoute, comme sur
  le Minimoog. On ne sait pas si la Grandmother a gardé le fondu.

**Les deux écarts « machine », écartés à l'écoute.** Le code contient deux options, désactivées, qui
suivraient la presse plutôt que le circuit :
- *résonance tenue* : au-dessus de 1 kHz, la régénération compenserait la paire d'attaque qui se
  linéarise, sans quoi l'auto-oscillation s'arrête vers 6 kHz ;
- *accord juste* : la vitesse moyenne des quatre étages suivrait la coupure demandée.

Écoutées en comparaison, elles ont été écartées au profit du circuit seul.

### 6.4 Historique en une phrase par version

- **Première échelle** : linéaire, saturée par une tanh à l'entrée seulement (le cas « saturé aux
  bords » d'Oyama).
- **Deuxième** : saturée à chaque étage par des tanh calées sur le SPICE, couplage de boucle à 1 Hz
  pour que l'auto-oscillation tienne jusqu'à 10 Hz, comme la presse le dit de la Grandmother.
- **Actuelle** : tirée du circuit ; le couplage à 23 Hz revient, ce qui annule le choix précédent.

### 6.5 Le plugin face au SPICE

Contrôle par `Tools/Render.cpp --calage` : mêmes essais, mêmes réglages, à la fréquence interne,
correspondance de niveau **0,5 en entrée du plugin = 1 V sur le 904A**. Les comparaisons de résonance
se font **à fondu égal** : sans cela, le plugin (sans fondu) est attaqué plus fort que le SPICE.

Sur un balayage complet, l'échelle tient le SPICE à **−52 dB** d'écart (carte 2N3904) et **−67 dB**
(carte 2N3392) [banc]. Le SPICE « 2N3392 » est `sim904a.py` avec la carte du 2N3392 donnée dans
`Source/Dsp.h` à la place du 2N3904.

| Essai | SPICE 904A (2N3392) | Grand-mère |
|---|---|---|
| H3 selon le niveau (0,25 / 1 / 2 / 4 V) | −57 / −32 / −17 / −12 dB | −56,8 / −32,6 / −16,8 / −11,8 dB |
| Pic selon le niveau (k = 2,3 ; 0,05 / 1 / 3 V) | 847 / 653 / 378 Hz | 850 / 650 / 375 Hz (pas de 25 Hz) |
| Auto-oscillation à 1 kHz, H2 / H3 | −46 / −54 dB | −47,6 / −53,6 dB |

Pour mémoire, la deuxième échelle (tanh calées) donnait, face au même SPICE avec la carte 2N3904 :

| Essai | SPICE 904A | 2e échelle | 1re échelle |
|---|---|---|---|
| Perte de grave à k = 3,78 (sans fondu) | −13,6 dB | −13,6 dB | −13,9 dB |
| H3 selon le niveau | −57 / −32 / −17 / −12 | −56 / −33 / −22 / −15 | tanh d'entrée seule |
| H2 selon le niveau | −65 / −54 / −44 / −48 | −58 / −46 / −41 / −40 | aucune |
| Pic selon le niveau (k = 2,3) | 850 / 650 / [voir correction] Hz | 850 / 675 / 425 Hz | 855 / 844 / 744 Hz |
| Auto-oscillation H2 / H3 | −46 / −54 | −47 / −55 | aucune / −55 |
| Justesse de l'auto-oscillation | −70 ct | ±10 ct | exacte |

### 6.6 Écarts et incertitudes

- **Le grave en auto-oscillation.** Avec le couplage à 23 Hz, l'auto-oscillation monte vers 200 Hz
  puis s'éteint dessous, et s'arrête aussi vers 6 kHz dans l'aigu, comme le SPICE. La presse dit au
  contraire de la Grandmother qu'elle tient sa résonance sur toute la plage et oscille juste sur tout
  le clavier. **C'est la contradiction la plus nette entre le circuit et la machine.** Le plugin suit
  le circuit ; seule une mesure de la vraie Grandmother tranchera.
- **Le fondu de régénération** : présent sur le 904A, absent du plugin. Avec le fondu, la perte de
  grave à résonance haute serait d'environ −25 dB au lieu de −14.
- **Gain d'entrée 0,071** : estimé, validé indirectement par le seuil de l'E490.
- **Carte du 2N3392** : générique en dehors du gain et de Cob.
- **Gamme** : le plugin n'a qu'une gamme continue (10 Hz à 20 kHz), avec les condensateurs de
  0,075 µF ; le commutateur de gamme du 904A n'a pas de sens ici.

---

## 7. L'enveloppe 911

### 7.1 Ce que dit la source

Schéma : 911, dessin 993-041815, figure 17, page 19 du manuel de service.

[schéma]
- Transistors PNP 2N4058, NPN 2N3392, JFET **2N4303**. Alimentation +12 et −6 V.
- **Condensateur de temps C1 de 10 µF**, marqué « + » : un chimique, entre le nœud de temps et −6 V.
- **Attaque** : Q1 (PNP, émetteur à +12 V) → 100 Ω → **1 MΩ (T1)** → C1 ; Q1 est bloqué par Q4 quand
  la bascule change d'état.
- **Déclin** : C1 → **1 MΩ (T2)** → 100 Ω → Q2 (interrupteur) → émetteur de Q8, un suiveur PNP dont la
  base est le potentiomètre de maintien (25 kΩ), entre deux ajustables (« Esus max », « Esus zero »)
  et une résistance « sélectionnée » sans valeur.
- **Relâchement** : C1 → **1 MΩ (T3)** → 100 Ω → Q3 vers la masse.
- **Sortie** : JFET en suiveur, source de courant ajustable pour le zéro, puis suiveur Q7.
- **Comparateur** : diviseur 33 kΩ / 33 kΩ de la sortie vers −6 V sur la base de Q9 ; paire Q9/Q10 avec
  une diode CL-1 qui compense le Vbe ; impulsion par 0,01 µF vers la bascule.
- **Bascule** : deux portes NON-OU à transistors, croisées par 47 kΩ.
- **Réglage** : T1 = 10 s, T2 = 2 ms, T3 = 10 s, maintien à 10, pour supprimer le « GLITCH » entre la
  fin de l'attaque et le plein maintien.

**Piège de lecture.** Sous la résistance qui mène le déclenchement à la bascule, la ligne du
comparateur croise une verticale avec un léger épaississement, plus petit que les points de jonction
du reste du dessin. Si c'était une jonction, déclenchement et comparateur attaqueraient les deux portes
ensemble, et la simulation de cette variante **n'a pas d'attaque** : elle part directement vers le
maintien. La seule lecture qui fonctionne : déclenchement vers une porte, impulsion du comparateur vers
l'autre [schéma, simulé].

### 7.2 Ce que la simulation montre

Script : `docs/spice/sim911.py` (comparateur seul, puis le 911 complet en transitoire, avec les deux
lectures de la bascule).

- **Attaque** : C1 se charge en RC vers **+12 V** (moins la saturation de Q1), à partir d'environ 0 V,
  et s'arrête quand la sortie atteint le seuil du comparateur, **environ +6 V** [calcul].
- Seuil à **6,33 V** en montant, 6,27 V en descendant (60 mV d'hystérésis) [simulé].
- **Rapport cible / crête : 1,86** (cible ajustée 11,8 V, crête 6,33 V) ; **2,0** par le calcul simple.
- **Crête atteinte en 0,78 τ.** En fin d'attaque, la pente vaut encore **46 %** de la pente de départ :
  l'attaque est presque droite, avec un sommet peu arrondi [simulé].
- **Déclin** : exponentielle vers la tension de maintien, τ = (T2 + 100 Ω) × 10 µF. Sans le réglage
  « Esus max », une marche : 6,33 V en crête, 5,9 V de maintien dans la simulation non réglée [simulé].
- **Relâchement** : exponentielle vers environ 0 V, τ = (T3 + 100 Ω) × 10 µF.
- **Plages** : τ de **1 ms** (100 Ω × 10 µF) à **10 s** (1 MΩ × 10 µF) pour les trois phases [calcul].
  Loi des potentiomètres non indiquée.
- **Sortie** : de 0 à environ +6,3 V. Le JFET ne charge pas C1 : les temps longs restent de vraies
  exponentielles [simulé].
- **C1 est un chimique** : l'absorption diélectrique (petite chute juste après la crête, relevée sur
  des Model D) peut donc exister sur un 911 [calcul, non simulé].

### 7.3 Ce que fait le plugin

`Source/Dsp.h`, structure `Adsr` :

- **L'attaque vise 1,9 fois la crête** et s'arrête à 1 : au milieu de la fourchette 1,86 à 2,0 du 911.
  Le coefficient vaut ln(1,9 / 0,9) ≈ 0,747, pour que la crête soit atteinte au temps affiché par le
  bouton. La crête arrive en 0,75 τ, proche des 0,78 τ simulés [calcul].
- **Déclin** : exponentielle vers le maintien ; le temps affiché est celui où l'écart est divisé par
  100 (ln 100 ≈ 4,6).
- **Relâchement** : exponentielle vers 0, même convention.
- **Relance** : depuis le niveau courant, comme sur le circuit.
- **Lois des boutons** : celles d'un potentiomètre « audio » dans un circuit RC, plus étirées en début
  de course pour l'attaque ; le code indique un calage « sur la machine » (cran 2 ≈ 150 ms d'attaque,
  ≈ 500 ms de déclin et de relâchement), dont la source n'est pas documentée ici [?].

Historique : l'attaque visait auparavant 1,3 fois la crête (pente de fin d'attaque à 23 % de la pente
de départ, contre 46 à 50 % sur le 911). En rendus comparés, le changement ne se voit presque pas en
niveau (différence à −65 dB sur le réglage de départ) ; il s'entend sur les attaques lentes, où la
montée devient plus droite.

| | 911 | Grand-mère |
|---|---|---|
| Attaque | RC vers 1,86 à 2,0 fois la crête, coupée au seuil | RC vers 1,9 fois la crête, coupée à 1 |
| Temps jusqu'à la crête | 0,7 à 0,78 τ | 0,75 τ |
| Déclin, relâchement | exponentiels | exponentiels |
| Maintien | asymptote du déclin : suit un mouvement du bouton avec la constante du déclin | suit le bouton à l'instant |
| Relance | depuis le niveau courant | depuis le niveau courant |

### 7.4 Écarts et incertitudes

- **Le maintien** suit le bouton à l'instant dans le plugin ; sur le 911, il glisse avec la constante
  du déclin. Petit écart, audible seulement si l'on tourne le bouton pendant une note tenue.
- **L'absorption diélectrique** et le « GLITCH » d'un 911 mal réglé : non reproduits.
- Rien ne dit que la Grandmother garde le rapport 1,9 du 911. Pour comparaison, l'enveloppe du Model D
  d'Idle Foundry vise 1,40 (amplitude) et 1,82 (filtre) [indépendant].
- Les diodes CL-1 du 911 et du 902 ne portent pas de type sur le schéma.

---

## 8. Le VCA 902

### 8.1 Ce que dit la source

Schéma : 902, dessin 993-041813, figure 9, page 11 du manuel de service. Transistors NPN 2N3392,
PNP 2N4058. Alimentation +12 et −6 V.

[schéma]
- **Sommateur de commande** (Q1 à Q5) : un ampli op en composants discrets, trois entrées de commande
  par 100 kΩ et une commande fixe (potentiomètre de 5 kΩ entre −6 V et la masse). Sa sortie est le
  point d'essai TP-L.
- **Commutateur EXP/LIN** à deux pôles. En EXP : contre-réaction de 3,9 kΩ, et TP-L attaque
  directement l'émetteur de la source de courant Q10. En LIN : contre-réaction de 100 kΩ avec deux
  résistances de décalage, et TP-L attaque l'émetteur de Q10 par 2,2 kΩ.
- **Source de courant Q10**, base sur la diode CL-1, alimentée par 750 Ω + un ajustable de 2,5 kΩ
  (INP BIAS) ; collecteur par 470 Ω vers la queue de la paire commandée.
- **Étage d'entrée Q6/Q7** : entrées par **8,2 kΩ** avec **1 kΩ** à la masse (division par 9,2) ;
  **1 kΩ** entre émetteurs, **10 kΩ** vers −6 V de chaque côté ; charges de **100 Ω + 25 Ω**
  d'ajustable (INP BAL).
- **Paire commandée Q8/Q9** : bases sur les collecteurs de Q6/Q7 ; émetteurs reliés par 100 Ω et par
  un ajustable de 100 Ω (Q8-Q9 BALANCE, « for newer models only ») dont le curseur reçoit le courant de
  Q10 ; charges de 150 Ω.
- **Sortie** : paire PNP Q11/Q12 avec source de courant Q13, charges de 680 Ω vers −6 V ; deux sorties
  complémentaires couplées en continu, sans condensateur.

**Procédure d'essai** [schéma] : TP-L ≈ 0 V en EXP à commande fixe 6, +0,24 V à 0 ; en LIN, +1,2 V à 0
et −4,8 V à 6. 0 dB à 1 kHz en entrée donne « environ +5 à +7 dB » en sortie. −60 dB au plus quand le
VCA est fermé ; souffle à −60 dB au plus. En entrée de commande, 0 V ne change rien et −6 V coupe tout.

### 8.2 Ce que la simulation montre

Script : `docs/spice/sim902.py` (cœur complet, Q6 à Q13, Q10 avec CL-1).

**Une seule paire commandée par sa queue**, pas deux VCA en cascade. L'entrée est convertie en courant
différentiel par Q6/Q7, rendue en tension sur 2 × 112 Ω, puis multipliée par le courant de queue de
Q8/Q9. Pour 0 dBu en entrée, la paire commandée ne voit qu'environ **25 mV différentiels**, quel que
soit le gain [calcul].

**Loi en EXP** :
- le sommateur donne 3,9/100 = 0,039 V par volt de commande sur l'émetteur de Q10, soit **13,1 dB/V**
  à 27 °C [calcul] ;
- 13 dB/V en bas de course, mais **comprimée en haut** : −3,7 dB pour le premier demi-volt sous le
  plein gain, −8,5 dB pour 1 V, −20 dB pour 2 V, −47 dB pour 4 V, −74 dB pour 6 V [simulé] ;
- la pente suit la température (rien ne compense V_T) ; CL-1 ne stabilise que le plein gain [calcul].

**Loi en LIN** [simulé] : courant de queue proportionnel à la commande, 2,2 mA à fond, avec deux
écarts :
- une **zone morte** d'environ 1 V de commande en bas de course : −61 dB à 1,0 V de commande, −27 dB à
  1,2 V ;
- une **compression en haut** : à mi-courant, −3,3 dB au lieu de −6 dB ; au quart, −7,5 au lieu de
  −11,8. Les 25 Ω d'émetteur par côté pèsent autant que la résistance dynamique des transistors à plein
  courant [calcul].

**Distorsion** [simulé, appairage parfait] :
- surtout **impaire** : H3 à −50 dB pour 0 dBu à plein gain ; −39 dB à 2 V crête ; −27 dB à 4 V crête ;
- **H3 monte quand le VCA se ferme**, à niveau d'entrée constant : −50 dB à plein gain, −42 dB à −6 dB,
  −37 dB à −14 dB, −35 dB à −24 dB, −34 dB à −34 dB. La contre-réaction d'émetteur perd son effet quand
  le courant baisse, et la paire travaille en tangente hyperbolique sur ses 25 mV [calcul] ;
- **H2 ne vient que du déséquilibre.** Avec un courant de saturation de Q8 10 % trop fort : H2 à −57 dB
  à plein gain, −42 dB à −14 dB, −40 dB à −34 dB, et un **saut continu de 118 mV** en sortie entre
  fermé et ouvert, sans signal : le « bruit sourd » d'un VCA mal réglé. Les ajustables du manuel
  servent à l'annuler.

**Écrêtage** [simulé] : doux et presque symétrique, +4,4 / −4,1 V par sortie pour 10 V crête en entrée.

**Gain** [simulé] : +0,6 dB par sortie, +6,6 dB entre les deux sorties. La procédure annonce +5 à
+7 dB sans dire comment elle mesure ; le chiffre colle si la mesure se fait entre les deux sorties, ce
qui reste à confirmer.

Remarque : un 902 décrit en ligne avec un « mode exponentiel trop faible » relève du défaut d'un
exemplaire, pas d'une loi du circuit.

### 8.3 Ce que fait le plugin

`Source/Dsp.h`, structure `Vca902` : le 902 **réduit à ses deux paires différentielles**.

- **Étage d'entrée Q6/Q7** : division par 9,2, 1 kΩ entre émetteurs, 0,54 mA par côté (10 kΩ vers
  −6 V). Il rend un courant différentiel, mis en tension sur 2 × 112,5 Ω.
- **Paire commandée Q8/Q9** : 25 Ω d'émetteur par côté (100 Ω entre émetteurs en parallèle sur
  l'ajustable de 100 Ω), courant de queue de 0 à 2,2 mA, donné par la commande.
- Chaque paire suit u = 2V_T·w + R·I·tanh(w), sortie proportionnelle à I·tanh(w). L'équation est
  résolue par Newton (trois itérations) sur w.
- **Loi retenue à l'écoute : linéaire.** La loi exponentielle existe dans le code (13,1 dB/V sur une
  course de 6 V, de −6 V tout coupé à 0 V plein gain), mais n'est pas exposée.
- Gain petit signal à plein courant ramené à 1.

**Ce que le modèle rend, sans rien caler à la main**, face à `sim902.py` :

| | SPICE | Grand-mère |
|---|---|---|
| LIN, à mi-courant | −3,3 dB | −3,4 dB |
| LIN, au quart du courant | −7,5 dB | −7,8 dB |
| EXP, premier demi-volt | −3,7 dB | −3,8 dB |

S'y ajoutent, par construction : un H3 qui monte quand le VCA se ferme, et un H2 avec une petite marche
continue à l'ouverture si la paire est déséquilibrée.

**Hypothèses**, faute de schéma de la machine :
- **niveau d'attaque** : 1,0 du plugin (5 V) arrive à **1,1 V crête** au 902, soit 0 dBu, son niveau
  d'essai. La machine a dû adapter les niveaux modulaires ; c'est le réglage à caler sur une mesure ;
- **pas de zone morte** en LIN : l'ajustable du 902 la supprime ;
- **déséquilibre** : courant de saturation de Q8 +1 %, un 902 réglé mais pas parfait.

### 8.4 Écarts et incertitudes

- La Grandmother n'a pas de commutateur EXP/LIN : **la loi qu'elle a retenue est inconnue.** Le choix
  linéaire est un choix d'écoute.
- Le niveau d'attaque de 1,1 V fixe à lui seul la quantité de H3 : c'est l'hypothèse la plus
  sensible du module.
- Les sorties complémentaires du 902 n'ont pas d'objet dans le plugin.

---

## 9. La réverbération à ressort 905

### 9.1 Ce que disent les sources

- Schéma : 905, dessin 993-042648, figure 14, page 16 du manuel de service.
- [schéma] Le signal sec (curseur du potentiomètre REVERBERATION, 10 kΩ) et le mouillé (Q2/Q3 après la
  ligne, autre moitié du double potentiomètre) sont sommés chacun par 10 kΩ sur la base de Q4, monté
  en émetteur commun. **Toute la sortie est donc inversée, sec compris.** C'est le « out of phase with
  the input » relevé par [modularsynthesis.com](https://modularsynthesis.com) [indépendant].
- Sur la Grandmother, le réglage Mix est un vrai fondu, de 100 % sec à 100 % mouillé, comme un 905
  non modifié [indépendant, SOS].

### 9.2 Ce que fait le plugin

`Source/Dsp.h`, classes `Spring` et `SpringTank` ; `Source/PluginProcessor.cpp` pour le mélange.

- **Fondu sec / mouillé** commandé par le bouton, comme sur la machine.
- **Inversion de toute la sortie**, sec et mouillé ensemble, comme sur le schéma.
- **Le ressort lui-même n'est pas tiré d'un circuit.** C'est un modèle générique : deux ressorts sommés
  en mono, chacun une boucle de réinjection autour d'une chaîne de 80 passe-tout étirés (la dispersion
  qui donne le « boïng »), d'une ligne de retard (37 et 43 ms) et d'un passe-bas à 4,3 kHz ;
  réinjection de 0,90 et 0,89, soit environ 2,5 s de queue ; passe-haut à 160 Hz en entrée et en
  sortie. Il tourne à la fréquence de l'hôte.

Un essai intermédiaire n'inversait que le mouillé. C'est faux, et ça s'entend : à 3 sur 10 de mélange,
le fondamental se creuse et la hauteur perçue baisse d'environ 10 cents.

### 9.3 Écarts et incertitudes

- On ne sait pas si la Grandmother a gardé l'inversion du 905 [?]. Le plugin suit le schéma.
- La cuve de la Grandmother (longueurs, nombre de ressorts, transducteurs) n'est pas documentée ici ;
  le modèle de ressort n'a été comparé à aucune mesure.

---

## 10. Utilitaires et modulation

- **Passe-haut des utilitaires** : 1 pôle (−6 dB/octave), **non commandé en tension** sur la machine
  [indépendant, SOS]. Le plugin fait de même, de 20 Hz à 20 kHz.
- **Atténuateur** : sans câble en entrée, il délivre une tension continue de +8 V, réglable de −10 à
  +10.
- **LFO** : sinus, scie descendante, rampe montante, carré ; échantillonneur-bloqueur sur du bruit,
  retiré à chaque début de cycle ; de 0,07 Hz à 1,3 kHz ; prise de synchronisation qui remet l'onde au
  début.
- **Glissando** à vitesse constante, de 4 ms à 4 s par octave, ne progressant que touche enfoncée.
- **Suivi de clavier du filtre** : 1:2, arrêt, 1:1. L'enveloppe peut déplacer la coupure de six
  octaves au plus.
- **Modes du VCA** : enveloppe, relâchement du clavier, bourdon.

Aucune de ces fonctions n'a fait l'objet d'une recherche de circuit : elles suivent le comportement
décrit par les essais et le manuel d'utilisation.

---

## 11. Mesures au banc

### 11.1 Méthode

Outil : `GrandmereBanc`, un hôte VST3 de mesure (`Tools/Banc.cpp`), et `Tools/banc/analyse.py`. Les
scripts propres à chaque plugin mesuré ne sont pas fournis. Enregistrements en flottants 32 bits, 48 kHz.

- **Réponse en fréquence** : bruit blanc (entrée audio pour Filter MINI, générateur de bruit interne
  pour les synthés) ; densité spectrale de la sortie divisée par celle de l'entrée, ou par celle d'un
  rendu filtre grand ouvert. Valeurs en dB relatifs à cette référence.
- **Auto-oscillation** : résonance au maximum, aucune entrée ; fréquence par interpolation du pic,
  harmoniques relatives au fondamental.
- **Saturation** : sinus à 100 Hz à niveaux croissants, filtre ouvert, résonance nulle.
- **Grand-mère** : mesurée dans le plugin (bruit interne) et sur l'échelle seule, en unités du
  mélangeur (1 = 5 V).

Les boutons n'ont pas la même loi d'un plugin à l'autre : on compare des comportements (perte de grave
selon la hauteur du pic, harmoniques, dépendance au niveau), pas des positions. Les niveaux d'entrée ne
sont pas calibrés d'un plugin à l'autre : comparer les tendances.

Plugins mesurés : Arturia Filter MINI, Mini V4, Memory V, Modular V3. Moog Mariana et les
Moogerfooger logiciels n'ont pas été mesurés.

**Important** : les colonnes « Grand-mère » des § 11.2 à 11.4 décrivent la **première échelle** du
plugin, depuis remplacée. Elles sont gardées parce qu'elles ont guidé la suite. L'échelle actuelle est
comparée au SPICE au § 6.5, et résumée au § 11.6.

### 11.2 Perte de grave avec la résonance (40 Hz, dB, relatif à résonance nulle) [banc]

| Résonance | Grand-mère (1re échelle) | Filter MINI | Mini V4 | Memory V | Memory V + compensation |
|---|---:|---:|---:|---:|---:|
| 25 % | −6,2 | −7,3 | −1,4 | −4,5 | −0,3 |
| 50 % | −9,9 | −11,2 | −5,1 | −8,0 | +1,3 |
| 75 % | −12,4 | −13,9 * | −14,4 * | −12,0 * | −1,2 * |
| 90 % | −13,9 | −15,4 * | −15,2 * | −14,7 * | −5,2 * |

\* déjà en auto-oscillation. Tous suivent la théorie 1/(1+k), sauf Memory V avec « Emphasis Bass
Compensation », un ajout absent de la machine d'origine.

### 11.3 Dépendance au niveau : le pic glisse-t-il quand on pousse ? [banc]

| Plugin | faible | moyen | fort | glissement |
|---|---|---|---|---:|
| Grand-mère (1re échelle, seule) | 855 Hz | 844 Hz | 744 Hz | −240 ct |
| Filter MINI | 955 Hz | — | 943 Hz | −22 ct |
| Mini V4 | 1 295 Hz | 1 148 Hz | 1 014 Hz | −420 ct |
| Memory V | 1 582 Hz | 1 588 Hz | 1 588 Hz | 0 |

Mini V4 « respire » fortement : c'est le comportement d'une échelle saturée à chaque étage
(Huovilainen, D'Angelo). Memory V ne bouge pas : sa saturation est ailleurs.

### 11.4 Auto-oscillation, relatif au fondamental [banc]

| Plugin | H2 | H3 | H5 | justesse |
|---|---:|---:|---:|---|
| Grand-mère (1re échelle) | −139 | −55 | −97 | exacte de 100 Hz à 8 kHz |
| Filter MINI | −150 | −42 | −70 | loi exponentielle de 37 Hz à 20 kHz |
| Mini V4 | −37 | −39 | −57 | stable, 0 cent de dérive sur 10 s |
| Memory V | −33 | −26 | −49 | — |

Filter MINI est parfaitement symétrique (aucune harmonique paire). Mini V4 et Memory V ajoutent une
asymétrie (H2) : signe d'un déséquilibre simulé entre transistors, ou d'un décalage continu.

**Saturation (sinus 100 Hz, H3)** [banc] :
- **Grand-mère, 1re échelle** : tanh classique, H3 qui monte de 12 dB quand le niveau monte de 6 dB
  (−88 dB à −30 dB, −29 dB au niveau plein du mélangeur, −13 dB à +12 dB).
- **Filter MINI**, Drive à 0 : quasi linéaire (−47 dB à 0 dBFS), mais H3 ne monte que d'environ 6 dB
  pour 6 dB : une loi de saturation différente d'une tanh simple. Drive à 0,5 : −16 dB à −6 dBFS.
  Drive à 1 : compression franche, sortie plafonnée vers −13 dBFS. Aucune harmonique paire, quel que
  soit le réglage.

**Ce qui n'a rien donné** :
- « Vintage Amount » de Mini V4 : aucune dérive mesurable, ni sur l'auto-oscillation ni sur
  l'oscillateur 1 (0,0 cent sur 10 s, trois notes identiques à 261,45 Hz). Soit il agit ailleurs, soit
  seulement avec l'interface ouverte : non concluant.
- Dispersion par voix de Memory V : la relance de note change l'état du filtre d'une façon que le banc
  ne contrôle pas encore : non concluant.

### 11.5 Modular V3, le 904A d'Arturia [banc]

Patch : entrée audio → filtre 1 (904A passe-bas) → sortie. Le volume général au maximum déclenche un
limiteur de sortie à +12 dBFS : mesures faites au volume par défaut.

- **Sans résonance, parfaitement linéaire** : sinus de 100 Hz de −40 à +30 dBFS, H3 toujours à
  −138 dB. Le réglage « Gain » du filtre ne change rien.
- **Avec résonance, dépendant du niveau** : à 50 %, le pic passe de 979 Hz (+10 dB) en petit signal à
  826 Hz, écrasé, à +20 dBFS. La non-linéarité est **dans la boucle de résonance seulement**, ce qui
  concorde avec l'« écrêtage doux par limitation de courant » que décrit Arturia.
- Perte de grave : −9 dB à 25 %, −14 dB (le maximum théorique) dès 50 %. La résonance atteint k = 4
  vers la moitié de sa course ; auto-oscillation dès 75 %.
- Auto-oscillation : sinus très pur (H3 à −68 dB, aucune paire), niveau constant de 40 Hz à 20 kHz.
- Loi du bouton de coupure : pas exponentielle (0,2 → 199 Hz, 0,3 → 1 kHz, 0,4 → 4 kHz, puis environ
  3 kHz par dixième).

Confronté au schéma du 904A et au clone E490 :

| Sur le vrai 904A | Sur Modular V3 |
|---|---|
| commutateur de gamme à 3 positions (1,2 / 0,3 / 0,075 µF) | un seul bouton continu, de 30 Hz à 21 kHz |
| « Regeneration » en fondu : monter la résonance baisse aussi l'entrée | grave plafonné à −14 dB, la valeur sans fondu : fondu probablement pas reproduit |
| la résonance baisse quand le signal monte (E490) | oui |
| auto-oscillation seulement au-dessus de 72 Hz environ (E490) | tient jusqu'à 40 Hz |
| distorsion interne dès ±3,8 V crête à crête en entrée (E490) | aucune sans résonance |
| paires 2N3392 appairées | aucune harmonique paire : appairage parfait |

Lecture : Modular V3 (moteur de 2016) associe une échelle linéaire et une saturation dans la boucle ;
Mini V4 (moteur de 2023) a une saturation répartie, une coupure qui respire et une asymétrie. On y voit
l'évolution annoncée par Arturia (« moteur reconstruit autour des non-linéarités »).

### 11.6 Tout le monde face au circuit

| | SPICE 904A | Grand-mère actuelle | Grand-mère (1re échelle) | Mini V4 | Modular V3 | Filter MINI | Memory V |
|---|---|---|---|---|---|---|---|
| Perte de grave, résonance haute | −25 dB (avec fondu) | non remesurée (sans fondu) | −14 | −15 | −14 | −15 | −15, ou −5 compensé |
| Glissement du pic quand on pousse (k = 2,3) | environ −470 ct (1 V) | environ −460 ct (1 V) [calcul] | −240 | −420 | −290 | −22 | 0 |
| H2 en auto-oscillation | −46 (écarts réels) | −47,6 | aucune | −37 | aucune | aucune | −33 |
| H3 en auto-oscillation | −54 | −53,6 | −55 | −39 | −68 | −42 | −26 |
| Auto-oscillation dans le grave | s'éteint | s'éteint (sous 200 Hz environ) | tient | — | tient (40 Hz) | tient (37 Hz) | — |

Le glissement de Grand-mère est calculé à partir des pics relevés au § 6.5 (850 → 650 Hz). Le
glissement de −290 ct de Modular V3 vient du tableau de synthèse d'origine ; la mesure détaillée du
§ 11.5 est faite à un autre réglage (979 → 826 Hz à 50 %).

---

## 12. Ce qui reste à vérifier sur une vraie machine

Toutes ces questions demandent une Grandmother, un oscilloscope et, idéalement, un analyseur de
spectre.

**Oscillateurs**
- Forme réelle de la scie : est-ce bien la scie courbée du Voyager ? Valeur de P selon la fréquence.
- Forme et symétrie du triangle.
- Largeur exacte de l'impulsion étroite (16 et 18 % selon SOS).
- Niveau de sortie des oscillateurs (10 V crête à crête supposés).
- Nature et amplitude de la dérive.

**Mélangeur**
- Seuil d'écrêtage, rapport entre les deux butées, et laquelle touche les crêtes positives.
- Loi des boutons de niveau (chargée ou non).
- Présence d'une compression avant la butée.

**Filtre**
- Fondu de régénération ou addition simple : mesurer la perte de grave à résonance haute (−14 ou
  −25 dB).
- Auto-oscillation dans le grave et dans l'aigu : tient-elle de 10 Hz à 20 kHz, comme le dit SOS, ou
  s'éteint-elle sous 200 Hz et au-dessus de 6 kHz, comme le 904A simulé ?
- Justesse de l'auto-oscillation sur le clavier.
- Harmoniques paires (appairage réel des transistors).

**Enveloppe**
- Rapport cible / crête de l'attaque (1,9 ?), lois des trois boutons de temps.
- Comportement du maintien quand on tourne le bouton.
- Absorption diélectrique après la crête.

**VCA**
- Loi : linéaire, exponentielle, ou autre.
- Niveau à l'entrée du VCA, et donc quantité de H3 selon le gain.
- Fuite de commande (« bruit sourd ») à l'ouverture.

**Réverbération**
- Inversion de phase de la sortie.
- Réponse de la cuve (temps, couleur, dispersion).

---

## 13. Fichiers fournis avec le dépôt

| Fichier | Rôle |
|---|---|
| `Source/Dsp.h` | oscillateurs, échelle 904A, VCA 902, enveloppe, LFO, dérive, ressort |
| `Source/PluginProcessor.cpp` | mélangeur CP3, trajet du signal, suréchantillonnage, mélange de la réverbération |
| `docs/spice/sim904a.py` | le 904A au transistor près : perte de grave, saturation, glissement du pic, auto-oscillation |
| `docs/spice/simcp3.py` | le mélangeur du panneau modèle 3 : point de repos, gain, butées, harmoniques, écrasement d'une voie faible, filtre anti-clic, effet de la queue PNP, forme du coude |
| `docs/spice/sim902.py` | le cœur du 902 : polarisation, lois EXP et LIN, distorsion selon le niveau et le gain, déséquilibre |
| `docs/spice/sim911.py` | le comparateur seul, puis le 911 complet en transitoire, avec les deux lectures de la bascule |
| `Tools/Render.cpp` | rendus hors ligne ; `--calage` contrôle l'échelle face au 904A simulé |
| `Tools/Banc.cpp`, `Tools/banc/analyse.py` | hôte de mesure et script d'analyse |

Les scripts SPICE se lancent avec `python <script> <chemin de ngspice_con> <dossier de sortie>`.
Modèles utilisés : 2N3904 (pour les 2N3392), 2N3906 (pour les 2N4058), 1N4148 (pour CL-1), et pour le
JFET 2N4303 un modèle générique (Vto −3 V, β 0,67 mA/V²) pris au milieu des plages de la fiche, valeurs
non vérifiées [?]. Le panneau 3A n'est pas simulé.

**Illisible, absent ou douteux dans le manuel** :
- 3A : valeur d'une résistance non imprimée (22 kΩ déduit) ; capacité de la sortie (+) sans étiquette.
- Panneau modèle 3 : loi des potentiomètres d'entrée et du MASTER GAIN non indiquée.
- 902 : type de CL-1 non donné ; on ne sait pas quels modèles ont l'ajustable Q8-Q9 BALANCE ; méthode
  de mesure des « +5 à +7 dB » non dite ; décalages en LIN : +0,95 / −5,05 V au calcul, +1,2 / −4,8 V
  dans la procédure, sans doute la tolérance des alimentations.
- 911 : type de CL-1 non donné ; résistance « sélectionnée » sans valeur ; loi des potentiomètres de
  temps non indiquée ; la jonction douteuse du § 7.1.
- Rien dans ce manuel ne dit comment Moog a adapté ces circuits dans la Grandmother.

---

## 14. Références

**Schémas et documents d'origine**
- *Moog Modular System Service Manual* : CP3 / panneau modèle 3 (993-042644), 3A (993-042239), 902
  (993-041813), 904A (993-041805), 905 (993-042648), 911 (993-041815).
  [synthfool.com/docs/Moog/modular/](https://synthfool.com/docs/Moog/modular/)
- Schéma du 904A, dessin R. A. Moog n° 1149 :
  [synthfool.com](http://www.synthfool.com/docs/Moog/modular/moog_904a.gif)
- *Minimoog Service Manual* :
  [synthfool.com](http://www.synthfool.com/docs/Moog/minimoog/Minimoog_Service_Manual.pdf)
- R. A. Moog, brevet US 3 475 623 (1969) : [Google Patents](https://patents.google.com/patent/US3475623) ;
  commentaire : [till.com](https://till.com/articles/moog/patents.html)
- Synthtech, manuel du E490 : [synthtech.com](https://synthtech.com/docs/E490_manual.pdf)
- neoretro, « Moog CP3 mixer DIY » : [neoretro.jimdofree.com](https://neoretro.jimdofree.com)
- modularsynthesis.com, pages 902, 904A, 905, 911, 921 : [modularsynthesis.com](https://modularsynthesis.com)

**Articles**
- T. Stinchcombe, *Analysis of the Moog Transistor Ladder and Derivative Filters* :
  [PDF](https://www.timstinchcombe.co.uk/synth/Moog_ladder_tf.pdf)
- A. Huovilainen, DAFx 2004 : [PDF](https://dafx.de/paper-archive/2004/P_061.PDF)
- V. Zavalishin, *The Art of VA Filter Design* : [PDF](https://www.discodsp.net/VAFilterDesign_2.1.2.pdf)
- S. D'Angelo et V. Välimäki, *Generalized Moog Ladder Filter, Part II*, 2014 :
  [Aaltodoc](https://aaltodoc.aalto.fi/server/api/core/bitstreams/7ebb6719-8c32-4e23-97ce-b6ebac589990/content)
- D. Yeh et al., IEEE TASLP 2010 : [PDF](https://ccrma.stanford.edu/~dtyeh/papers/yeh10_taslp.pdf)
- M. Holters et U. Zölzer, EUSIPCO 2015 :
  [PDF](https://new.eurasip.org/Proceedings/Eusipco/Eusipco2015/papers/1570103545.pdf)
- A. Simper, *Circuit to Code*, ADC 2020 :
  [diapositives](https://cytomic.com/files/dsp/adc-2020-andrew-simper-circuit-to-code-slides.pdf)
- Oyama, DAFx 2026, comparaison de modèles d'échelle à SPICE :
  [article](https://www.dafx.de/paper-archive/2026/papers/DAFx26_paper_29.pdf),
  [banc d'essai](https://github.com/oyama/ladder-filter-testbench)
- J. Pekonen, V. Lazzarini, J. Timoney, J. Kleimola et V. Välimäki, EURASIP Journal on Advances in
  Signal Processing, 2011, article 785103 (scie du Voyager) :
  [Springer](https://link.springer.com/article/10.1155/2011/785103)
- Liste synth-diy, sur la dérive des oscillateurs :
  [archive](https://synth-diy.org/pipermail/synth-diy/2013-June/143632.html)

**Essais, annonces et documentation de fabricants**
- Annonce de la Grandmother : [Matrixsynth](https://www.matrixsynth.com/2018/05/moog-music-officially-announces-new.html)
- Sound On Sound, essai de la Grandmother : [SOS](https://www.soundonsound.com/reviews/moog-grandmother)
- Sound On Sound, GForce Minimonsta : [SOS](https://www.soundonsound.com/reviews/gforce-minimonsta)
- Sound On Sound, Minimoog V face au Minimoog : [SOS](https://www.soundonsound.com/node/4914469)
- Sound On Sound, Arturia Memory V : [SOS](https://www.soundonsound.com/reviews/arturia-memory-v)
- Sound On Sound, Filter MINI : [SOS](https://www.soundonsound.com/news/arturia-release-free-minimoog-style-filter-plug)
- Sound On Sound, Moogerfooger logiciels : [SOS](https://www.soundonsound.com/reviews/moog-moogerfooger-plug-ins)
- MusicTech, Moog Mariana : [MusicTech](https://musictech.com/reviews/plug-ins/moog-mariana-review-synth-plugin/)
- Synthtopia, réédition du Model D : [Synthtopia](https://synthtopia.com/?p=72666)
- Synthtopia, appli Model D : [Synthtopia](https://www.synthtopia.com/?p=94833)
- Arturia, TAE : [arturia.com](https://www.arturia.com/technology/tae) ;
  manuel Mini V 2.6 : [PDF](https://downloads.arturia.com/products/mini-v/manual/MiniV_Manual_2_6_0_EN.pdf) ;
  manuel Modular V 3 : [PDF](https://www.arturia.com/api/download/products/modular-v/manual/Modular_V_Manual_3_0_0_EN.pdf)
- S. D'Angelo, portfolio : [dangelo.audio](https://dangelo.audio/portfolio)
- U. Heckmann sur Diva : [KVR](https://www.kvraudio.com/forum/viewtopic.php?p=4770964)
- Idle Foundry, CA-72 : [GitHub](https://github.com/idlefoundry/ca-72)

---

*Les noms de marques et de produits cités appartiennent à leurs propriétaires. Grand-mère n'est ni
affilié aux sociétés citées ni approuvé par elles ; ces noms servent seulement à décrire l'objet de la
recherche.*
