# Fae : le système visuel

Direction par défaut : **Classique**.
Source unique des valeurs : `src/design-system.h`. Ce fichier dit les règles et **quoi appeler**, le code dit les nombres. Si les deux se contredisent, c'est un défaut à corriger.

L'accueil ASCII est validé à part : il ne suit pas ce document et ne change pas.

## Les règles

1. **Un cadre, une pièce.** L'onglet ouvert, l'adresse et les favoris sont UNE forme sombre (`Surface::piece`) posée sur le cadre violet (`Surface::canvas`). Les autres onglets n'ont pas de fond : l'espace les sépare, le survol les montre.
2. **Quatre coins égaux.** On donne UN rayon : 10 pour un contrôle, une ligne, l'onglet ouvert et la page, 12 pour un panneau, 14 pour un champ ou une image. Une fenêtre flottante garde l'arrondi, le bord et l'ombre de Windows (`NativeUI::ConfigurePopup`).
3. **Le logo a sa place.** Entier, au début de la rangée d'onglets, à la taille d'un bouton. Rien ne le recouvre. Un seul dessin : `src/fae-logo.h`. En haut, il ouvre le menu principal.
4. **Rien ne couvre les favoris.** Un menu ou un panneau de la barre s'ouvre sous eux : `BarAnchor(région)`. Il prolonge la pièce : carré en haut, deux coins de 12 en bas, la même ombre pour tous (`Attached`).
5. **Un seul voile.** Tout dialogue, impression comprise, assombrit la fenêtre entière à 72 %. Seule exception : ce qu'un site demande (alerte, ouvrir une application) n'assombrit que sa page, à la même force, car les autres onglets restent utilisables.
6. **Deux familles.** Instrument Serif 24 pour les titres de panneaux et de dialogues, Geist pour tout le reste : 14 (lignes, onglets, adresse), 13 (favoris), 12 (détails, sections). Chiffres tabulaires.
7. **La pêche est rare** : progression, instant présent, action principale. **La lavande dit l'état** : focus, curseur de saisie, interrupteur allumé, volume, dossiers, Hermès. Jamais de beige ni de jaune pâle.
8. **Une couleur neutre est un rôle.** On écrit `Design::Tone(Surface::hover)`, jamais un gris ni un `#`. C'est ce qui fait marcher les six couleurs, la fenêtre privée et les thèmes Chrome. Ne jamais mélanger un niveau du cadre (23 à 27) et un niveau de la pièce (29 à 62) : la couleur entre les deux n'existe pas.
9. **Une icône vient de `src/fae-icons.h`**, jamais d'un tracé recopié.
10. **De vraies données seulement.** Une image de page, une taille, une durée : mesurée ou absente.
11. **Le mouvement explique, puis s'arrête.** Survol 120 ms, panneau 180 ms. Une action au clavier ne s'anime pas. Au repos, aucune image n'est dessinée.
12. **L'anneau de focus est au clavier.** Une surface ouverte à la souris ne montre aucun anneau avant la première touche.
13. **Un texte trop long s'efface**, avant son bord, jamais au milieu d'une lettre (`FadedText`) ; dans un panneau, trois points.
14. **Des mots de tous les jours.** Ni « moteur », ni nom de fichier, ni mot de développeur dans un texte affiché ; français et anglais dans `i18n-catalog.inc`.

## Quoi appeler

Tout se peint dans un `Chrome&`, en DIP. La surface garde ses clics, son focus et son mouvement ; elle donne `hover` et `press` (0 à 1).

| Besoin | Fonction | Fichier |
|---|---|---|
| Fond d'une forme | `chrome.Round(boîte, rayon, niveau)`, `chrome.FillBox(boîte, rayon, couleur)` | `chrome.h` |
| Contour, focus | `chrome.StrokeCorners`, `chrome.FocusRing(boîte, rayon)` | `chrome.h` |
| Quatre coins à la main | `chrome.FillRadii(boîte, hg, hd, bd, bg)` | `chrome.h` |
| Icône | `chrome.Icon(L"loupe", boîte, 18)`, `chrome.TintedIcon(nom, boîte, taille, couleur)` ; clé `"fae:loupe"` là où un tracé est attendu | `fae-icons.h` |
| Icône d'un site | `chrome.DrawSiteImage(image, boîte, opacité, côté)` | `chrome.h` |
| Image qui remplit | `chrome.ImageCover(image, boîte, rayon, par_le_haut)` | `chrome.h` |
| Texte, titre serif | `chrome.Text(…)`, `chrome.PanelTitle(…)` | `chrome.h` |
| Bouton (principal ou discret) | `Kit::Button`, largeur `Kit::ButtonWidth` | `fae-kit.h` |
| Interrupteur 38 × 20 | `Kit::Switch(chrome, boîte, on, état)` | `fae-kit.h` |
| Curseur | `Kit::Slider(…, plein)` : voie épaisse jusqu'à l'encoche de 100 % (`plein`), trait fin au-delà ; `Kit::SliderValue(piste, x)` ; `Spot::knob` et `Page::SetValue` pour la souris et le lecteur d'écran | `fae-kit.h`, `sheet.h` |
| Champ (plaque sous un EDIT) | `Kit::Field(chrome, boîte, édité, erreur)` | `fae-kit.h` |
| Segment | `Kit::Segments` puis `Kit::Segment(chrome, Kit::SegmentBox(…), …)` | `fae-kit.h` |
| Fond d'une ligne, tête de panneau, section | `Kit::RowPlate`, `Kit::Title`, `Kit::Section` | `fae-kit.h` |
| Menu | `ContextMenu::Command`, `With(ligne, icône)`, `Section`, `Separator`, `Cell(id, nom, icône, colonnes, haute)` ; `Item::shape` : `Row`, `Cell`, `Side`, `Tile`, `Button`, `Media`, `Step` ; ouvrir avec `contextMenu.Track` | `context-menu.h` |
| Bulle | `chromeTip.Hover(TipContent(texte), cible, …)` ; `Content::picture` ajoute une image | `tooltip.h` |
| Dialogue | la spécification de `modal.h` ; à la main : `DialogKit::Kit` (`Button`, `Switch`, `Fill`, `DrawGlyph`), `DialogKit::Hollow()`, `Rule()`, `Focus()` | `modal.h` |
| Page de Fae dans un onglet (erreur, plantage) | `ErrorPages::Head(titre, Extras, mono)` : polices, couleurs et rayons du thème en variables CSS, politique de contenu stricte | `error-pages.h` |
| Fenêtre flottante | `PopupKit::CreatePopup` ou `NativeUI::ConfigurePopup(h, NativeUI::nativeCornerRadius)` | `tooltip.h`, `native-ui.h` |
| Feuille ou petit panneau de la barre | une `Sheet::Page` (dessin et zones cliquables dans `Body`), ouverte par une `Sheet::Door` ; `Width()` non nul : petit panneau accroché à droite | `sheet.h` |
| Panneau accroché sous la barre (ombre, coins de 12) | `NativeUI::Attached::Set(fenêtre)` ; pour un menu, `contextMenu.attach = true` avant `Track` | `attached.h` |
| Image d'un fichier, d'une page déjà vue | `FilePreview`, `PagePictures` : toujours hors du fil de l'interface, libérées à la fermeture | `file-preview.h`, `page-picture.h` |
| Où l'accrocher | `BarAnchor('K')` ; `BarPanelAnchor(région, écart)` si le panneau ajoute son écart lui-même | `main.cpp` |
| Image d'une page ouverte | `TakePagePicture(onglet)`, puis `PagePictures::Of(onglet)` (nul tant qu'elle n'est pas là) | `page-picture.h` |

## Jetons

### Couleurs (Nuit violette)

| Rôle | Jeton | Valeur |
|---|---|---|
| Cadre ; bouton discret, champ d'un panneau | `Surface::canvas` ; `raised` | `#2B2340` |
| Pièce, menu, panneau, dialogue | `Surface::piece`, `panel`, `menu` | `#1A1522` |
| Onglet survolé / pressé (sur le cadre) | `Surface::tabHover` / `tabPress` | `#3B3251` / `#51486A` |
| Creux : adresse, champ, segment | `Surface::field` | `#28203B` |
| Trait, bord d'une fenêtre flottante | `Surface::line` | `#352D4B` |
| Survol / choisi / pressé (sur la pièce) | `Surface::hover` / `selected` / `pressed` | `#403757` / `#504472` / `#51486A` |
| Texte / second / atténué | `Text::primary` / `label` / `muted` | `#F7F3FC` / `#CFC5DE` / `#A99FBC` |
| Pêche, encre dessus | `Palette::peach`, `onPeach` | `#FFA98A`, `#2A1A12` |
| Lavande, encre dessus | `Palette::lavender`, `onLavender` | `#C9B6FF`, `#1A1522` |
| Sélection de texte | `Palette::selection` | `#5B4A86` |
| Danger / fermer la fenêtre | `Danger` | `#FF968A` / `#C42B1C` |

Six jeux de couleurs (`Palette::themes`) : Nuit violette, Prune, Aubergine, Lavande, Minuit, Encre. Réglage `color-theme`, **Réglages › Apparence › Couleur**. Une fenêtre privée est toujours bleue (`Palette::privateTheme`).

### Ce que la personne règle (`fae-theme.json`, thème Chrome)

`src/chrome-theme.h` lit, `ApplyLook` (`extensions.h`) pose. Toutes les clés sont dans `assets/fae-theme.example.json` ; absentes, rien ne change au pixel. Une clé inconnue ou une valeur inutilisable est laissée de côté et nommée dans le journal, le reste s'applique ; un fichier illisible garde l'apparence d'avant. Une fenêtre privée n'en suit rien.

**Couleurs facultatives.** `line` et `selected` épinglent un niveau de la rampe. `neon` (l'onglet ouvert, l'adresse, l'accueil ASCII), `success`, `warning`, `info` et `danger` sont des encres d'état.

**Arrondis.** Quatre rayons, et aucun autre : `Radius::control` (10), `field` (14), `panel` (12), `popup` (12).

- Un rayon plus petit que son contrôle s'écrit `Radius::Of(n)` (`Radius::Corner{n}` pour une constante) : sa valeur de dessin, à l'échelle de `control`. Une page web de Fae prend `Radius::Css()` : `--rc`, `--rf`, `--rp`.
- **Rond par nature, donc rond quel que soit le thème** : ce dont le cercle est le sens. Avatar et pastille de profil ou de conteneur, point d'état, bouton de lecture, roue d'attente, bout d'un trait ou d'une barre de progression. Leur rayon s'écrit en nombre, la moitié du côté.
- **Un contrôle n'est pas rond par nature** : interrupteur, curseur, case, étiquette et compteur suivent `control`, et deviennent carrés à 0.
- Un rayon ne dépasse jamais la moitié de la forme (`Radius::Cap`, `CornerBox`).
- **La fenêtre, les popups et ceux des extensions** sont coupés par Windows, qui n'a que trois coins : carré (`popup` à 0), 4 (moins de 6), 8 (6 et plus). `NativeUI::WindowCorner()` choisit ; aucun nombre exact n'est possible sans perdre l'ombre et le bord de Windows. Sous Windows 10, une fenêtre reste carrée. La fenêtre porte la bordure de Windows (`NativeUI::EdgeNatively`) ; à coins carrés, Windows 11 n'en montre pas et Fae trace le même trait (`resize-border.h`). Rien en plein écran.

**Onglets en veille.** Des marques qui s'ajoutent (`src/sleep-look.h`) : atténué, grisé, barré ; « Normal » seul. Atténué et grisé sont deux forces du même effet : ensemble, la plus forte.

### Mesures

| Élément | Taille |
|---|---|
| Rangée d'onglets / adresse / favoris | 44 / 40 / 30 |
| Onglet | 180 (215 dès 1500 de large) ; 88 au moins, puis la rangée défile (un onglet épinglé est une tuile de 46) ; l'ouvert 168, puis 130 dès que les autres passent sous 100 ; 4 d'écart |
| Onglet épinglé | Une tuile à fond et bord, icône de 20, l'ouverte cerclée de l'accent, au rayon du thème. En haut : 46 de large, puis un trait (12). Sur le côté : grille de carrés (48 au moins, 6 d'écart) sous l'adresse ; en icônes seules, carrés de 40. `DrawPinTile`, `chrome.h` |
| Barre d'outils en rangée | Réglage `side-toolbar` (éteint), onglets sur le côté : navigation, adresse et outils dans la barre de fenêtre (40), au-dessus des favoris ; la colonne ne garde que profil (menu principal), épinglés et onglets. `size.pinned` (28 à 64) de `fae-theme.json` règle les tuiles |
| Logo | de x 0 à 44, dans la rangée d'onglets ; ailes de 24 de large |
| Bouton d'outil | 34, icône 18, 2 d'écart |
| Adresse | 760 au plus, centrée sur la fenêtre ; réglage « Toute la largeur » : de la navigation aux outils (pas en Cadre effacé) |
| Page | à 8 du bord, coins bas de 10 |
| Ligne de menu ou de panneau, bouton | 34 |
| Panneau | 12 de marge, 14 en haut |

### Favoris, quand la place manque

Écarts fixes et serrés (2), « N autres » au bout à droite. Dans l'ordre : les sites perdent leur nom **en partant de la fin** (les dossiers le gardent) ; puis seulement « N autres ». Un favori sans nom le dit au survol. `BookmarksBar::Arrange`, `src/bookmarks-bar.h`.

Un titre fait d'espaces ou de caractères de largeur nulle compte pour « sans nom ». Un séparateur est un favori vers `www.separator.mayastudios.com` (format de fichier inchangé) : un trait de 1 DIP, 7 de large. Onglets sur le côté, le réglage « Favoris en rangée » remet la barre au-dessus de la page, à droite du panneau.

## Les trois directions, une seule « Disposition »

Constante `kUiDirection`, réglée dans **Réglages › Apparence › Disposition**. Le changement est immédiat. Ce réglage choisit à la fois la direction et la place des onglets, en quatre vignettes : En haut, Une rangée, Sur le côté, Icônes seules (`LayoutOf`, `SetLayout`). Il n'y en a pas d'autre pour la même chose. Une fois par profil, quand les onglets n'ont plus la place de leur titre, Fae propose de les mettre sur le côté.

| Direction | Structure |
|---|---|
| Classique (défaut) | Le logo puis les onglets, l'onglet ouvert dans la pièce, l'adresse, les favoris |
| Cadre effacé | Une rangée : navigation, adresse, onglets, outils |
| Rail vertical | Les onglets dans la colonne compacte à gauche |

## Une ligne par surface

| Surface | Fichier | Ce qui la définit |
|---|---|---|
| Rangée d'onglets | `chrome.h`, `tab-title.h` | L'ouvert descend dans la pièce ; les autres sans fond. × au survol. Un onglet qui joue garde son haut-parleur. Bulle : titre, site et vraie image de la page |
| Menu principal | `main-menu.h` | Sous le logo : en ce moment (sons, téléchargements), cette page, six portes, profils, outils |
| Barre d'outils | `chrome.h` | Les icônes d'extensions épinglées se réordonnent au glisser-déposer (ou par leur menu : gauche, droite) ; Boutons fantômes de 34, icônes de 18, aucune plaque au repos ; une extension y met son icône, sa pastille (9, coin bas droit de l'icône, lavande sans couleur choisie) et son titre, pour l'onglet affiché (`extension-icons.h`) ; le téléchargement en cours montre son pourcentage |
| Champ d'adresse | `chrome.h`, `address-popup.h` | Creusé dans la pièce, centré ; suggestions accrochées au pied de la barre, un trait entre pages et recherches |
| Vue partagée | `split-view.h`, `chrome.h` | 8 entre deux pages ; au-dessus de chacune un bandeau de 32 : icône, site, « remettre en onglet » au survol, croix. Celui de la page active est au ton « choisi ». Rien en plein écran ni en Mode Focus : les cadres au survol (`split-frames.h`) y prennent le relais |
| Groupes d’onglets | `tab-groups.h`, `groups-integration.h` | Une pastille de la couleur du groupe (encre sombre) avant son premier onglet, un filet de 2 sous chacun ; sur le côté, à gauche de la ligne. Huit couleurs, ni beige ni jaune pâle |
| Conteneurs | `containers.h`, `containers-integration.h` | Un filet de 3 de sa couleur en haut de l’onglet ; sur le côté, au bord droit de la ligne. Cookies et stockage à part ; les extensions du profil y sont, avec leurs données à part (`container-extensions.h`) |
| Barre de favoris | `bookmarks-bar.h` | Geist 13 ; vraie icône de dossier ; tous là, l'icône seule quand la place manque |
| Menus | `context-menu.h` | Lignes de 34, icône de 18, raccourci en petit texte ; positions de vue partagée en tuiles ; un dossier de favoris est une liste avec sous-menus, ou des tuiles (Réglages › Favoris) |
| Étoile | `bookmark-popover.h` | L'image de la page, le nom, l'adresse, le dossier, Retirer et Terminé |
| Sons | `sheet.h`, `audio-sheet.h` | Toutes les sources de même taille, en grille d'une à trois colonnes : image de 192 × 108, entière et jamais agrandie, un curseur, une valeur à droite. L'encoche « 100 % » est écrite sous la piste, aux 72 % sur toutes les lignes ; au-delà, l'amplification jusqu'à 300 % en trait fin. Une seule source : un petit panneau de 400 à droite |
| Téléchargements | `sheet.h`, `download-sheet.h` | Une feuille à cartes (aperçu du fichier, nom, taille), « Tout voir » l'ouvre en grand, par jour. En cours : « x sur y Mo · temps restant » ; un dossier à droite de chaque fichier. Sans aperçu possible : la grande icône du type ; fichier effacé : la même, voilée |
| Historique | `sheet.h`, `history-sheet.h` | Sept jours en tête, une ligne par site, l'heure en abscisse ; dessous, en images les seules pages qui en ont une, les autres en lignes à côté. Un titre s'écrit en entier ou pas du tout (sa bulle l'a). « Liste » montre le même jour en lignes, de la dernière page à la première |
| Favoris (feuille) | `sheet.h`, `bookmark-sheet.h` | Une rangée de quatre favoris les plus visités, d'abord ceux qui ont une image, les autres sur une plaque avec leur icône ; la barre de favoris est repliée ; puis une plaque par dossier, dans les colonnes libres ; tout s'y range, renomme et déplace |
| Extensions | `sheet.h`, `extension-sheet.h` | Petit panneau du même gabarit : icône, nom, version, interrupteur ; Gérer et Ajouter |
| Mots de passe | `settings-panel.h`, `modal.h` | Une rubrique des réglages ; la liste des comptes dans le dialogue commun |
| Réglages | `settings-tab.h`, `settings-panel.h`, `settings-visuals.h` | Un vrai onglet. En haut les rubriques et la recherche, dessous un seul sujet : six lignes de 44 au plus, le reste derrière « Plus d'options ». Un aperçu seulement en Apparence et Onglets, fait de la vraie fenêtre réduite hors du fil d'interface. Rubriques, recherche et contenu tiennent dans une même colonne centrée de 1156 au plus. Hermès montre l'état de sa connexion et ses cinq dernières tâches |
| Recherche dans la page | `find-bar.h` | Accrochée à droite sous la barre : champ de 264 avec son compte, casse, mot entier, précédent, suivant ; occurrences en violet clair, la courante en pêche soulignée |
| Dialogues | `modal.h` | Titre serif 22, bouton principal pêche à droite |
| Demandes de site, mot de passe à enregistrer | `origin-prompt.h`, `modal.h` (`Scope::Anchor`) | Accrochées sous l'adresse, 392 de large : une question, des boutons de même largeur (Refuser, Cette fois, Toujours) |
| Mode lecture | `reader.h` | L'article seul sur la pièce, 680 de large, titre serif, texte de 19, gras de la vraie graisse 600 ; rien n'est téléchargé |
| Impression | `print-dialog.h` | 820 × 560 : la feuille à gauche sur le cadre, les réglages à droite, sous le voile commun (imprimante, papier, orientation, marges, pages, fonds) ; une colonne sous 852 de large |
| Profils | `profile-menu.h`, `profile-dialog.h`, `profile-delete-dialog.h` | Lignes des menus ; la couleur du profil sur sa seule icône |
| Premier lancement | `onboarding.h`, `onboarding-kit.h`, `onboarding-parts.h` | Une fenêtre de 720 × 580 au ton de la pièce ; Fae y est dessiné par ses propres formes, net à toute échelle, avec les favoris vraiment importés et leurs icônes. Le bouton principal est pêche à chaque étape ; le profil : le nom et les douze icônes entières, dessous les deux curseurs côte à côte |
| Bulles et messages | `tooltip.h`, `context-toast.h` | Geist 13, le raccourci en texte de 12 atténué |
| Images des pages | `page-picture.h`, `page-sight.h` | Jamais une page presque unie, un contrôle de sécurité ou une fenêtre de consentement : l'icône du site à la place |
| États vides | chaque panneau | Une phrase atténuée sous le titre, jamais d'illustration |
| Page d'erreur | `error-pages.h`, `crash-page.h` | Sans icône : titre serif, une phrase, deux boutons ; certificat refusé : « Retour » en premier, le code sous « Détails techniques » ; puis le site proche déjà visité si l'adresse a une faute, et vos dernières pages sur ce site |
| Mode Focus | `focus-mode.h` | Le même bandeau, flottant à 4 du bord |
| Mode Plume, panneau latéral | `side-panel.h` | Jetons de panneau, Geist 13 |
| Hermès : pastille et marques | `chrome.h` | Lavande, réservée à Hermès ; un point sur ses onglets, plein tant que l'utilisateur ne les a pas vus ; sous 980 de large, la pastille se réduit à son point |
| Hermès : bandeau de tâche | `hermes-ui.h` | 106 de haut, en haut de la page, sur ses onglets seulement : titre serif, la tâche, Arrêter et Reprendre la main ; dessous, ses dernières étapes faites et celle en cours. Un filet lavande de 2 autour de la page |
| Hermès : curseur fantôme | `hermes-ui.h` | Flèche lavande et étiquette de 3 à 6 mots, 220 ms, ne capte aucun clic |
| Accueils | `main.cpp`, `assets/home/ascii.html` | Dessin ASCII validé tel quel ; seul son fond suit la couleur de la pièce, page privée comprise |

## Choix à connaître

- **× des onglets inactifs.** Affichée au survol, à droite : fermer un onglet sans l'activer est un geste courant.
- **Réglages** : un vrai onglet, mais dessiné par Fae ; il ne charge aucun moteur de rendu.
- **Recherche dans la page** : 456 de large, pour « respecter la casse » et « mot entier ».
- **Demandes de site** : l'adresse du site, pas son nom ; un nom est choisi par le site, une adresse ne ment pas.
- **Bandeau d'Hermès** : pas d'étapes à venir. Fae ne connaît que ce qu'Hermès fait et a fait.
- **Extensions** : pas de compte de publicités bloquées ; uBlock Origin Lite ne le donne pas.
- **Vidéo détachée** : la fenêtre et ses boutons appartiennent au moteur ; Fae lui donne son bord et ses coins.
- **Fenêtres flottantes** : l'arrondi, le bord et l'ombre viennent de Windows (coins égaux de 8), pas de coins dessinés. Une fenêtre composée à la main ne peut pas contenir les vrais champs de saisie et coûte à chaque image.
- **Onglets de même largeur.** Une largeur qui bouge avec le titre déplace la cible sous le pointeur.
- **Suggestions sans vignette** : Fae n'a pas d'image d'une page qui n'est pas ouverte.

- **Favoris et historique sans image** : une page dont Fae n'a pas d'image devient une ligne.

## Mémoire des surfaces

Une fenêtre native cachée naît sans surface (1 px de haut) : elle ne la réserve qu'à sa première ouverture (`WM_SIZE`). Les tiroirs ouverts dès le lancement coûtaient environ 5 Mo à `fae.exe`.
