# Grand-mère

Un synthétiseur semi-modulaire monophonique au format VST3, refait d'après un classique de
l'analogique : ses modules, son câblage interne, ses 35 prises de patch, son arpégiateur, son
séquenceur et sa réverbe à ressort.

Il est gratuit et ses sources sont ouvertes. Il fait partie de la collection **Analogue Touch**
(https://analogue-touch.github.io).

![La façade de Grand-mère](images/facade.png)

*Read this in English: [README.md](README.md)*

> **Version bêta.** Le son est arrêté, mais la façade peut encore bouger. Si tu tombes sur un défaut,
> [ouvre un ticket](https://github.com/analogue-touch/grandmere/issues/new/choose) sur ce dépôt.

## Ce qu'il y a dedans

- **Deux oscillateurs.** Quatre formes d'onde, synchro, modulation de fréquence linéaire. La dent de
  scie est arrondie comme celle de la machine.
- **Un mélangeur qui sature** comme le circuit à transistors d'origine : linéaire, puis une butée
  franche, plus haute en positif qu'en négatif.
- **Un filtre en échelle 4 pôles** tiré du schéma, transistor par transistor, et vérifié face à une
  simulation SPICE du circuit.
- **Une enveloppe ADSR à condensateur et un VCA à paires différentielles.** Tous deux suivent les
  schémas des modules dont la machine descend.
- **Une réverbe à ressort**, un LFO avec échantillonneur-bloqueur, un passe-haut, un atténuateur et
  un multiple.
- **Les 35 prises de la façade**, qu'on câble à la souris. Un clic sur une entrée déjà branchée
  reprend le câble ; un double-clic le retire.
- **L'arpégiateur et le séquenceur.** Ils se calent sur le tempo de l'hôte, avec trois séquences
  de 256 pas enregistrées dans le projet.
- **Des préréglages.** Dix sont fournis, et tu enregistres les tiens avec ses boutons et ses câbles.

Tout le travail de recherche est décrit dans [docs/](docs/README.md) : les circuits,
les mesures, les choix faits à l'écoute et ce qui reste incertain.

## Installer (Windows, 64 bits)

1. Télécharge `Grandmere-0.1-beta-windows-x64.zip` sur la
   [page des versions](https://github.com/analogue-touch/grandmere/releases) et décompresse-le.
2. Copie le **dossier `Grandmere.vst3`** (le dossier entier) dans l'un de ces deux endroits :
   - **Sans droits d'administrateur :** `%LOCALAPPDATA%\Programs\Common\VST3\` (colle-le dans la
     barre d'adresse de l'Explorateur ; crée les dossiers s'ils n'existent pas) ;
   - **Pour tous les utilisateurs :** `C:\Program Files\Common Files\VST3\` (Windows demande les droits).
3. Relance ton logiciel de musique, ou demande-lui de rechercher de nouveaux plugins.
   Grand-mère apparaît parmi les instruments, sous « Analogue Touch ».

Remarques :
- Beaucoup d'hôtes lisent le premier dossier, pas tous. Si le tien ne le fait pas, ajoute-le dans les
  réglages des plugins, ou prends le second.
- Si l'hôte refuse de remplacer le fichier, ferme-le avant de copier : il verrouille le plugin
  tant qu'il est chargé.
- Le plugin n'est pas signé. Si SmartScreen ou ton antivirus proteste, clic droit sur le zip,
  Propriétés, coche **Débloquer**, puis décompresse. Le SHA-256 de chaque zip est dans les notes de
  version, pour vérifier ce que tu as téléchargé.

Une version pour Mac viendra plus tard.

## Préréglages

Clique sur le scotch **PRÉRÉGLAGES** de la façade, dans la main gauche :

- **Enregistrer le patch…** garde tous les boutons et tous les câbles sous le nom de ton choix ;
- **Mes préréglages** liste les tiens ;
- **Ouvrir le dossier** ouvre `Documents\Analogue Touch\Grand-mère\Préréglages`.

Chaque préréglage est un petit fichier `.grandmere` en texte lisible, que tu peux partager. Les
séquences de l'arpégiateur et les touches PLAY et HOLD n'en font pas partie : elles restent dans le
projet.

## Compiler

Il faut CMake 3.22 ou plus récent et un compilateur C++17. Sous Windows, ce sont les Build Tools de
Visual Studio 2022.

```
git clone --recursive https://github.com/analogue-touch/grandmere.git
cd grandmere
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target Grandmere_VST3 GrandmereRender
```

JUCE 8.0.4 est inclus comme sous-module, dans `JUCE/`. Le plugin se trouve ensuite dans
`build\Grandmere_artefacts\Release\VST3\`.

### Outils

- **`GrandmereRender <dossier>`** fait jouer le plugin sans hôte. Il écrit une série de scénarios en
  WAV (basse, résonance, synchro, ressort, arpège…) et des captures de la façade. Deux variantes :
  - `GrandmereRender --prereglages <dossier>` rend une phrase par préréglage d'usine. Il vérifie
    aussi qu'un patch enregistré revient identique, et que des fichiers piégés, une boucle de patch
    qui s'emballe et un projet abîmé ne cassent rien ;
  - `GrandmereRender --calage` contrôle le filtre face au circuit simulé.
- **`GrandmereBancUI`** chronomètre le dessin de la façade.
- **`docs/spice/`** contient les simulations SPICE des circuits d'origine (ngspice 47).

## Signaler un problème

[Ouvre un ticket](https://github.com/analogue-touch/grandmere/issues/new/choose) : le formulaire
demande la version, ton hôte, ta version de Windows et ce que tu as fait. Un court extrait audio ou un
préréglage enregistré aide beaucoup. Les questions et les idées sont les bienvenues aussi.

## Licence

Grand-mère est un logiciel libre sous licence **GNU AGPL v3** (voir [LICENSE](LICENSE)) : tu peux
l'utiliser, l'étudier, le modifier et le partager, tant que ce que tu partages reste sous la même
licence, avec ses sources. Il est construit
avec [JUCE](https://juce.com), utilisé ici sous cette même licence.

La police de la façade est **Silkscreen**, de Jason Kottke, sous licence SIL Open Font License 1.1
(voir [ressources/Silkscreen-OFL.txt](ressources/Silkscreen-OFL.txt)).

Les noms de marques cités dans le papier de recherche appartiennent à leurs détenteurs. Grand-mère
n'est ni lié à ces fabricants, ni approuvé par eux.

## Soutien

Grand-mère est gratuit, sans contrepartie. Si tu veux donner un coup de pouce, tu peux laisser un
pourboire sur ma page Ko-fi, « Touf - Analogue-touch ». Rien n'est verrouillé derrière.

---

Fait par Touf. Le code et la recherche ont été écrits avec l'aide d'une IA ; chaque choix de son a
été tranché à l'oreille.
