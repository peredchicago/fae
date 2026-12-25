<div align="center">

<img src="docs/captures/banniere.png" alt="Fae : le logo, le nom et la fenêtre du navigateur sur son accueil" width="100%">

**Les onglets, la barre d’adresse, les panneaux et les réglages sont dessinés par le programme, pas par une page web.**

![Windows 10 et 11](https://img.shields.io/badge/Windows-10_et_11-5B4A86?style=flat-square) ![C++17](https://img.shields.io/badge/C++-17-5B4A86?style=flat-square) ![Moteur WebView2](https://img.shields.io/badge/moteur-WebView2-5B4A86?style=flat-square) [![Licence MIT](https://img.shields.io/badge/licence-MIT-FFA98A?style=flat-square)](LICENSE)

[Promesses](#les-promesses) · [Installer](#installer) · [Compiler](#compiler) · [Limites connues](#limites-connues) · [English](README.md)

</div>

![Une page ouverte dans Fae](docs/captures/page.png)

## Les promesses

Chacune se vérifie dans le code ou vient avec sa mesure.

1. **Aucune télémétrie.** Fae n'a ni compte, ni serveur, ni statistiques d'usage. Dans la minute qui suit le lancement, sur un profil neuf, `fae.exe` n'a ouvert aucune connexion réseau. Le moteur WebView2 en a ouvert une, vers Microsoft (`tools\dev\startprobe.py`).
2. **Ce que vous tapez reste sur votre PC jusqu'à la touche Entrée.** Les suggestions de l'adresse sont calculées sur place. Rien ne part vers un moteur de recherche pendant la frappe.
3. **Aucune publicité dans le navigateur lui-même.** Pas de raccourci sponsorisé, pas de fil d'actualité, pas de moteur de recherche mis en avant contre paiement.
4. **Vos mots de passe restent chez vous.** Windows les chiffre pour votre compte utilisateur, et ils ne sont gardés que sur votre PC.
5. **Aucun agent n'entre sans votre accord.** Le pont est coupé au départ et ne répond qu'aux programmes du même ordinateur. Un agent travaille dans ses propres onglets. Des vôtres, il ne voit que le titre et le site.
6. **La fluidité d'abord.** Une économie de mémoire qui fait saccader Fae est refusée.
7. **Léger avec beaucoup d'onglets.** Mémoire de tout le navigateur, en Mo, sur deux tours :

| Pages ouvertes | Fae | Edge | Brave |
|---|---|---|---|
| 1 site | 416–421 | 447–448 | 411–418 |
| 5 sites | 810–815 | 790–798 | 957–980 |
| 15 sites | 562–915 | 1692–1697 | 1826–1846 |
| 15 sites + YouTube | 948–1006 | 2163–2176 | 2430–2433 |

Mémoire privée, profils neufs, un seul PC, décembre 2026. De un à cinq sites, l'écart est faible ou s'inverse. Vos chiffres seront différents.

## Ce qu'il fait

| | |
|---|---|
| **Onglets** | En haut ou sur le côté. Leur titre reste lisible quand il y en a beaucoup. Vue partagée jusqu'à trois pages, mise en veille des onglets inactifs. |
| **Vie privée** | Bloqueur de publicités intégré, fenêtre privée, profils séparés. Ni compte ni serveur Fae. |
| **Mots de passe** | Coffre chiffré par Windows, import depuis un autre navigateur. |
| **Extensions** | Celles du Chrome Web Store, et les scripts utilisateur. |
| **Accueil** | Trois styles : ASCII, Calme et Plume. Interface en français et en anglais. |
| **Pont vers un agent** | Pour l'agent Hermès. Coupé au départ, il n'écoute que sur cet ordinateur. |

| Beaucoup d'onglets | L'historique | Les réglages |
|---|---|---|
| ![Dix onglets aux titres lisibles](docs/captures/onglets.png) | ![L'historique du jour, en liste](docs/captures/historique.png) | ![La page Général des réglages](docs/captures/reglages.png) |

Les captures montrent un profil neuf et des pages inventées, avec l'interface en anglais.

### Ce que Fae contacte

- les pages que vous ouvrez et le moteur de recherche choisi ;
- le Chrome Web Store, pour mettre à jour vos extensions ;
- Google Traduction, seulement quand vous demandez de traduire une page ;
- les sites des favoris que vous importez, pour leur icône, et le site d'un son en cours, pour sa pochette ;
- Microsoft, à travers le moteur WebView2 : les contrôles SmartScreen, les mises à jour et les diagnostics du moteur suivent les règles de Microsoft et vos réglages Windows.

## Installer

Il n'y a pas encore de version prête à télécharger : il faut compiler Fae, puis lancer `fae.exe`. Rien n'est installé dans Windows. Le profil (favoris, sessions, mots de passe) reste dans le dossier de `fae.exe`.

## Compiler

Il vous faut :

- Windows 10 ou 11, 64 bits, avec le moteur WebView2 (déjà présent sur Windows 11) ;
- [Git](https://git-scm.com/) et [Python 3.12](https://www.python.org/downloads/) ;
- environ 4 Go de mémoire libre et 2 Go de disque.

Clonez le dépôt avec Git. L'archive ZIP de GitHub ne suffit pas : le numéro de version vient de l'historique. Puis, dans PowerShell, depuis le dossier du projet :

```powershell
powershell -ExecutionPolicy Bypass -File .\setup.ps1   # compilateur et SDK WebView2, vérifiés par empreinte
py -3.12 build-lottie.py                               # bibliothèque d'animation ThorVG
py -3.12 tools\release\build.py --preview --out build\fae
.\build\fae\fae.exe
```

Tout s'installe dans le dossier du projet, sans droits administrateur. La compilation prend environ cinq minutes. Un nouveau build remplace le programme et garde le profil du même dossier.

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

- Fae ne se met pas à jour tout seul. Une nouvelle version demande un nouveau build.
- `fae.exe` n'est pas signé : Windows peut afficher un avertissement au premier lancement.
- Certaines extensions Chrome ne marchent pas, ou pas entièrement : WebView2 ne leur donne pas tout ce que donne Chrome.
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

## Licence

Fae est un fork de valsbrowser, de Valentin Salvador (ValXXII), sous licence MIT : [LICENSE](LICENSE) et [FORK-NOTICE.txt](FORK-NOTICE.txt). Composants tiers : [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md). Le nom et le logo de Fae ne sont pas couverts par la licence MIT : [TRADEMARKS.md](TRADEMARKS.md). Signaler une faille : [SECURITY.md](SECURITY.md).
