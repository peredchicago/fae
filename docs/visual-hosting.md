# Hébergement visuel d'une WebView2 (CompositionController)

Note écrite avant le retrait du panneau de chat (`src/chat-panel-view.h`, supprimé avec les
annotations et les agents). C'était le seul endroit du code où une WebView2 était hébergée « en visuel » ; le principe
est gardé ici pour un usage futur. Le code d'origine était dans
`src/chat-panel-view.h` : fonctions `EnsureDComp`, `RootOf`, `Seat`, `Create`, `HostMessage`.

## Fenêtré ou visuel

- **Fenêtré** (ce que font les onglets) : `ICoreWebView2Environment::CreateCoreWebView2Controller(hwnd)`. WebView2 crée
  sa propre fenêtre enfant `Chrome_WidgetWin_*`, reçoit seule la souris, le clavier et l'UI Automation. Fond opaque,
  coins carrés, pas de transparence par-dessus d'autres fenêtres.
- **Visuel** : `ICoreWebView2Environment3::CreateCoreWebView2CompositionController(hwnd)`. Aucune fenêtre : la page est
  rendue dans un visuel DirectComposition que l'hôte place où il veut. Fond transparent possible
  (`ICoreWebView2Controller2::put_DefaultBackgroundColor` avec alpha 0), coins antialiasés dessinés par la page,
  superposition au-dessus d'autres contenus. En échange, **l'hôte doit tout relayer** : souris, curseur, UI Automation.

## Mise en place

1. `dcomp.dll` chargée depuis System32 (`LoadLibraryExW(..., LOAD_LIBRARY_SEARCH_SYSTEM32)`),
   `DCompositionCreateDevice(nullptr, IID_IDCompositionDevice, &dc)` : un device sans DXGI suffit.
2. `dc->CreateVisual(&webVisual)` : le visuel qui recevra la page.
3. Pour chaque fenêtre hôte : `dc->CreateTargetForHwnd(hwnd, TRUE, &target)`, `dc->CreateVisual(&root)`,
   `target->SetRoot(root)`, puis `root->AddVisual(webVisual, FALSE, nullptr)`. Pour changer d'hôte :
   `RemoveVisual` sur l'ancienne racine, `AddVisual` sur la nouvelle, `put_ParentWindow(newHost)`.
4. À la création : `compositionController->put_RootVisualTarget(webVisual)`, puis `QueryInterface` vers
   `ICoreWebView2Controller` pour `put_Bounds` / `put_IsVisible` / `get_CoreWebView2` comme d'habitude.
5. Après chaque changement d'arbre ou de taille : `dc->Commit()`.
6. Fenêtre popup transparente : `WS_EX_NOREDIRECTIONBITMAP` ; ce que la page ne peint pas laisse voir dessous.
   Fenêtre enfant : peindre son fond dans `WM_ERASEBKGND` (couleur du thème) pour éviter le flash blanc.

## Ce que l'hôte doit relayer

- **Souris** : dans la procédure de la fenêtre hôte, tout `WM_MOUSEFIRST..WM_MOUSELAST` dans le rectangle de la page
  part en `SendMouseInput(kind = message, keys = GET_KEYSTATE_WPARAM(w), data, point relatif à la page)`.
  `data` = delta de molette (`WM_MOUSEWHEEL`/`WM_MOUSEHWHEEL`, dont les coordonnées sont en écran : `ScreenToClient`)
  ou bouton X. `SetCapture` sur bouton enfoncé, `ReleaseCapture` au relâché. `TrackMouseEvent(TME_LEAVE)` au premier
  `WM_MOUSEMOVE`, et `WM_MOUSELEAVE` → `SendMouseInput(COREWEBVIEW2_MOUSE_EVENT_KIND_LEAVE, ...)`.
- **Focus clavier** : au clic, `controller->MoveFocus(PROGRAMMATIC)` ; le clavier est ensuite celui de WebView2.
- **Curseur** : `add_CursorChanged` → `get_Cursor(&h)` ; dans `WM_SETCURSOR` (HTCLIENT), `SetCursor(h)`.
- **UI Automation** : `WM_GETOBJECT` avec `UiaRootObjectId` → `ICoreWebView2CompositionController2::get_AutomationProvider`
  → `IRawElementProviderSimple` → `UiaReturnRawElementProvider(hwnd, w, l, provider)`.

## Limites mesurées (19 novembre 2026)

- Accessibilité : en hébergement visuel, l'UI Automation donnait une page vide et coupait l'arbre de la fenêtre
  principale. Le panneau était donc fenêtré par défaut, le visuel seulement derrière une variable d'environnement.
  À revérifier avec Narrateur avant toute adoption.
- Repli obligatoire : sans `dcomp.dll` ou sans `ICoreWebView2Environment3`, revenir à l'hébergement fenêtré.
- Chaque déplacement passe par `put_Bounds` + `Commit` : ne jamais redimensionner à chaque image d'une animation,
  déplacer seulement.
