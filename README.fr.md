<div align="center">

<img src="docs/captures/banniere.png" alt="Fae : le logo, le nom et la fenêtre du navigateur sur son accueil" width="100%">

**Les onglets, la barre d’adresse, les panneaux et les réglages sont dessinés par le programme, pas par une page web.**

![Windows 10 et 11](https://img.shields.io/badge/Windows-10_et_11-5B4A86?style=flat-square) ![C++17](https://img.shields.io/badge/C++-17-5B4A86?style=flat-square) ![Moteur WebView2](https://img.shields.io/badge/moteur-WebView2-5B4A86?style=flat-square) [![Licence MIT](https://img.shields.io/badge/licence-MIT-FFA98A?style=flat-square)](LICENSE)

**[Télécharger Fae pour Windows](https://github.com/peredchicago/fae/releases/latest/download/Fae-Setup.exe)**

[Promesses](#les-promesses) · [Installer](#installer) · [Origine](#origine) · [Compiler](#compiler) · [Limites connues](#limites-connues) · [English](README.md)

</div>

Fae est parti d'un fork de [valsbrowser](https://github.com/VALXXII/valsbrowser), de Valentin Salvador. [Ce qui vient de lui, ce qui est nouveau](#origine).

![Une page ouverte dans Fae](docs/captures/page.png)

## Les promesses

Chacune se vérifie dans le code ou vient avec sa mesure.

1. **Aucune télémétrie.** Fae n'a ni compte, ni serveur, ni statistiques d'usage. Dans la minute qui suit le lancement, sur un profil neuf, `fae.exe` n'a ouvert aucune connexion réseau. Le moteur WebView2 en a ouvert une, vers Microsoft (`tools\dev\startprobe.py`).
2. **Ce que vous tapez reste sur votre PC jusqu'à la touche Entrée.** Les suggestions de l'adresse sont calculées sur place. Rien ne part vers un moteur de recherche pendant la frappe.
3. **Aucune publicité dans le navigateur lui-même.** Pas de raccourci sponsorisé, pas de fil d'actualité, pas de moteur de recherche mis en avant contre paiement.
4. **Vos mots de passe restent chez vous.** Windows les chiffre pour votre compte utilisateur, et ils ne sont gardés que sur votre PC.
5. **Aucun agent n'entre sans votre accord.** Le pont est coupé au départ et ne répond qu'aux programmes du même ordinateur. **Une fois autorisé, un agent utilise vos sessions connectées** : sur un site où vous êtes connecté, il agit en votre nom. Il n'a pas de profil séparé. Il travaille dans ses propres onglets ; des vôtres, il ne voit que le titre et le site. Vous pouvez l'arrêter ou reprendre la main à tout moment.
6. **La fluidité d'abord.** Une économie de mémoire qui fait saccader Fae est refusée.
7. **Léger avec beaucoup d'onglets.** Mémoire de tout le navigateur, en Mo, sur deux tours :

| Pages ouvertes | Fae | Edge | Brave |
|---|---|---|---|
| 1 site | 416–421 | 447–448 | 411–418 |
| 5 sites | 810–815 | 790–798 | 957–980 |
| 15 sites | 562–915 | 1692–1697 | 1826–1846 |
| 15 sites + YouTube | 948–1006 | 2163–2176 | 2430–2433 |

**Fae gagne ici parce qu'il ferme les pages quittées.** Au départ, il garde jusqu'à six onglets cachés chargés et décharge ceux quittés depuis le plus longtemps. L'onglet reste dans la rangée et sa page se recharge quand vous y revenez : la première image a pris environ 0,2 s dans nos essais, la page entière jusqu'à 0,6 s, ou 1,6 s avec trois extensions. Avec 15 sites, il restait 3 à 8 pages chargées dans Fae, toutes dans Edge et Brave. Un onglet épinglé, un texte tapé, un appel, un téléchargement ou un site autorisé à vous notifier (sauf YouTube) empêche le déchargement. Dans Réglages › Performances, Fluide ne décharge rien, sauf si Windows manque de mémoire.

Mémoire privée, profils neufs aux réglages d'origine, un seul PC, décembre 2026. De un à cinq sites, l'écart est faible ou s'inverse. Vos chiffres seront différents.

## Ce qu'il fait

| | |
|---|---|
| **Onglets** | En haut ou sur le côté. En haut, les titres se coupent quand il y en a beaucoup, puis la rangée défile ; sur le côté, ils gardent toute leur largeur. Vue partagée jusqu'à trois pages. Les onglets inactifs sont mis en veille ou déchargés, sauf ceux d'un site que vous avez autorisé à vous notifier. |
| **Recherche** | Un seul champ pour les adresses, le web, les onglets ouverts, les favoris, l'historique et les actions de Fae, dans la barre d'adresse et sur la page d'accueil. |
| **Vie privée** | Bloqueur de publicités intégré, fenêtre privée, profils séparés. Ni compte ni serveur Fae. |
| **Mots de passe** | Coffre chiffré par Windows, mots de passe solides proposés à l'inscription, import depuis un autre navigateur. |
| **Extensions** | Celles du Chrome Web Store, et les scripts utilisateur. |
| **Accueil** | Trois styles : ASCII, Calme et Plume. Interface en français et en anglais. |
| **Pont vers un agent** | Pour l'agent Hermès. Coupé au départ, il n'écoute que sur cet ordinateur et utilise vos sessions connectées. |

| Beaucoup d'onglets | L'historique | Les réglages |
|---|---|---|
| ![Dix onglets aux titres lisibles](docs/captures/onglets.png) | ![L'historique du jour, en liste](docs/captures/historique.png) | ![La page Général des réglages](docs/captures/reglages.png) |

Les captures montrent un profil neuf et des pages inventées, avec l'interface en anglais.

### Ce que Fae contacte

- les pages que vous ouvrez et votre moteur de recherche : Google au départ, un autre dans les réglages ;
- le Chrome Web Store, pour mettre à jour vos extensions ;
- GitHub, une fois par jour, pour savoir si une nouvelle version de Fae est sortie (Fae installé seulement ; se désactive) ;
- Google Traduction, seulement quand vous demandez de traduire une page ;
- les sites des favoris que vous importez, pour leur icône, et le site d'un son en cours, pour sa pochette ;
- Microsoft, à travers le moteur WebView2 : les contrôles SmartScreen, les mises à jour et les diagnostics du moteur suivent les règles de Microsoft et vos réglages Windows.

## Installer

1. Téléchargez [Fae-Setup.exe](https://github.com/peredchicago/fae/releases/latest/download/Fae-Setup.exe) (Windows 10 ou 11, 64 bits).
2. Ouvrez-le. Fae n'est pas signé, Windows peut donc afficher un avertissement : *Informations complémentaires*, puis *Exécuter quand même*. La [page de la version](https://github.com/peredchicago/fae/releases/latest) donne l'empreinte SHA-256 du fichier pour le vérifier avant.

Fae s'installe pour votre compte Windows seulement, dans `%LOCALAPPDATA%\Programs\Fae`, sans droits administrateur. Votre profil (favoris, sessions, mots de passe) est dans le même dossier. Ensuite, Fae se met à jour tout seul (voir plus bas). Fae se désinstalle depuis les réglages de Windows ; il demande avant de supprimer le profil.

### Mises à jour

Une fois par jour, Fae regarde si une version plus récente est sortie sur ce dépôt et la télécharge. Elle s'installe quand vous fermez Fae, ou aussitôt avec *Redémarrer Fae* ; vos onglets reviennent et votre profil est gardé. Chaque version est signée : avant de lancer un installateur, Fae le vérifie avec la clé publique qu'il contient (`src/self-update.h`). Un fichier modifié en route, ou sur GitHub, est refusé. *Réglages › Général › Plus d'options* contient l'interrupteur et *Vérifier les mises à jour*. Un dossier compilé par vous ne se met jamais à jour.

La version 0.3.2161 ne sait pas encore le faire : lancez une fois le nouvel installateur.

Fae apparaît ensuite dans la liste des navigateurs par défaut de Windows. Vous seul pouvez l'y choisir.

## Compiler

Il vous faut :

- Windows 10 ou 11, 64 bits, avec le moteur WebView2 (déjà présent sur Windows 11) ;
- [Git](https://git-scm.com/) et [Python 3.12](https://www.python.org/downloads/) ;
- environ 4 Go de mémoire libre et 2 Go de disque.

Clonez le dépôt avec Git. L'archive ZIP de GitHub ne suffit pas : la compilation y lit son commit. Puis, dans PowerShell, depuis le dossier du projet :

```powershell
powershell -ExecutionPolicy Bypass -File .\setup.ps1   # compilateur et SDK WebView2, vérifiés par empreinte
py -3.12 build-lottie.py                               # bibliothèque d'animation ThorVG
py -3.12 tools\release\build.py --preview --out build\fae
.\build\fae\fae.exe
```

Tout reste dans le dossier du projet, profil compris (à côté de `fae.exe`), sans droits administrateur. La compilation prend environ cinq minutes. Un nouveau build remplace le programme et garde le profil du même dossier.

Pour un raccourci dans le menu Démarrer :

```powershell
powershell -ExecutionPolicy Bypass -File .\install-shortcut.ps1 -Executable build\fae\fae.exe
```

## Vérifier

```powershell
py -3.12 tests\run_native.py           # tous les essais natifs, longs à compiler
py -3.12 tests\run_native.py address   # seulement ceux dont le nom contient « address »
py -3.12 tests\logo\run_tests.py       # un seul dessin du logo dans tout le programme
```

`tools\dev\` contient les bancs de mesure (fluidité, démarrage, mémoire). Ils demandent `pip install psutil websockets`.

## Limites connues

- Fae ne se met à jour qu'en se fermant : une fenêtre laissée ouverte des semaines garde sa version. Microsoft met à jour le moteur WebView2.
- Tampermonkey s'installe, mais ses scripts ne tournent pas : WebView2 ne donne pas aux extensions la fonction qu'il lui faut. Fae exécute lui-même les scripts simples.
- Fae n'est pas signé : Windows peut afficher un avertissement au premier lancement.
- Certaines extensions Chrome ne marchent pas, ou pas entièrement : WebView2 ne leur donne pas tout ce que donne Chrome.
- `prototype.log`, à côté de `fae.exe`, garde le nom des sites ouverts hors fenêtre privée, jamais la page ni la recherche : 1 Mo, puis un ancien fichier. Il ne quitte pas votre PC ; effacer vos données de navigation le supprime.
- Pas de synchronisation entre ordinateurs.
- Windows 64 bits seulement.
- Le client du pont Hermès n'est pas dans ce dépôt.

## Où trouver quoi

| Dossier ou fichier | Contenu |
|---|---|
| `src\main.cpp` | la fenêtre, les onglets et le moteur ; chaque panneau a son en-tête `src\*.h` |
| `src\design-system.h`, [DESIGN.md](DESIGN.md) | les valeurs et les règles visuelles |
| `src\fae-logo.h` | le logo, source unique |
| `src\i18n-catalog.inc` | les textes, français et anglais |

## Origine

Fae est un fork de [valsbrowser](https://github.com/VALXXII/valsbrowser), de Valentin Salvador (VALXXII), un navigateur Windows natif sur WebView2. Une bonne part du socle de Fae est son travail.

| | |
|---|---|
| **Vient de valsbrowser** | la fenêtre native et son dessin Direct2D, les onglets, la vue partagée, les profils, le coffre de mots de passe, l'import depuis un autre navigateur, les favoris, les téléchargements, l'impression, le son par site |
| **Ajouté dans Fae** | le déchargement des onglets et les réglages de mémoire, les extensions du Chrome Web Store, les scripts utilisateur, la traduction, le mode lecture, le panneau latéral, le pont vers un agent, une nouvelle interface et ses pages d'accueil |
| **Retiré** | le chat, les agents intégrés, les annotations de pages, l'ancien système de mise à jour (Fae a le sien) |
| **Changé** | le moteur de recherche de départ : Google au lieu de DuckDuckGo |

Ce dépôt part d'une copie propre : l'historique antérieur n'y est pas.

## Licence

MIT, avec l'avis de copyright d'origine de Valentin Salvador (ValXXII) : [LICENSE](LICENSE) et [FORK-NOTICE.txt](FORK-NOTICE.txt). Composants tiers : [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md). Le nom et le logo de Fae ne sont pas couverts par la licence MIT : [TRADEMARKS.md](TRADEMARKS.md). Signaler une faille : [SECURITY.md](SECURITY.md).
