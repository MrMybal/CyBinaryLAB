# Build the CyBinaryLab manual

Use **Node.js 22+** and **CyDoc 0.2.0**, pinned to the official repository's [`9837f81`](https://github.com/MrMybal/CyDoc/tree/9837f81) revision on `main`. CyDoc is not published to npm; do not install an unrelated registry package named `cydoc`.

## Prepare the toolchain

Keep a checkout or extracted archive of that revision under this workspace's ignored `internal/` or `toolchain/` directory. In the CyDoc source directory, run:

```powershell
npm ci
npm run build
```

From the CyBinaryLab repository root, point `CYDOC_CHECKOUT` at that built source directory and generate the manual:

```powershell
$env:CYDOC_CHECKOUT = (Resolve-Path .CyDocBuild/internal/upstream-9837f81/CyDoc-9837f81).Path
node .CyDocBuild/build.mjs build
node .CyDocBuild/build.mjs check
node .CyDocBuild/verify.mjs
```

Adjust the checkout path to its actual location. `build.mjs` rejects a toolchain version other than 0.2.0. Both CyDoc `build` and `check` compile, validate and **write** `../Documentation`; `verify.mjs` inspects the export without rebuilding it. Generation and reading need no GitHub Actions. Reading needs neither Node.js nor a server.

## Maintain the content

Edit English originals under `manual/en/`, then complete `manual/fr/` with the same page IDs, explicit anchors, media/node/port IDs, parents and learning-path destinations. Increment `revision` when meaning changes and set `sourceRevision` only once French is current. The mandatory editions must pass the translation gate before export.

The existing six pages retain their IDs and anchors. `quickstart` adds a guided investigation; `troubleshooting` groups symptom/check/remedy/result explanations. The tree groups desktop guides under `overview`, keeps MCP and library integration together, and exposes help separately. Explicit previous/next links guide reading independently of tree order. Diagrams are compiled to accessible SVG; only the useful `graph` module is enabled. No Three.js, image, video or gallery runtime is needed.

Read the pinned CyDoc guides in `ai/README.md`, `ai/UPDATE.md`, `ai/INTEGRATION.md` and `ai/AUTHORING.md` before changing the integration. Keep private notes and verification artifacts in `internal/`, outside the content roots. Assistant instructions are generated separately as `Documentation/DocAI.md`; never add them to manual navigation or search. Do not repair generated bundles or manifests by hand.

`build.mjs` installs the application-owned `reader.html` entry template after each successful CyDoc build/check. It keeps the official classic-script bootstrap and adds application metadata plus the local `assets/reader.css` stylesheet. This small layout override keeps the enlarged graph canvas and node description visible when its text view is open. The generic book favicon retains the reader's default appearance; no application logo is available. Edit these source inputs and rebuild rather than patching exported files.

## Verify and distribute

`verify.mjs` checks complete EN/FR page and anchor parity, revision alignment, reading paths, media identities, compatibility with the previously committed routes, local runtime files and README/help destinations. CyDoc validates links, diagram/graph destinations and assets during compilation.

Open `Documentation/Documentation.html` directly through `file://`. Check the tree, outline, previous/next links, both languages, search results, diagrams and graph text/exploration/enlargement controls at desktop and narrow widths. Reading notes in **My space** belong to browser storage, separately from application cases. Check Help/F1 on the target application when available; headless reader checks alone do not establish native application behavior.

Ship the **complete** `Documentation/` folder. Existing CMake rules copy it beside the executable and install it under `bin/Documentation/`. Help/F1 already percent-encodes the local path and targets `#/en/overview` or `#/fr/overview`; these routes stay valid. Keep `.CyDocBuild/` and its dependencies out of the distributed manual. If old copied media are ever removed, prepare a fresh export in an isolated application layout before replacing a distribution; preserve unrelated files.

# Générer le manuel CyBinaryLab

Utilisez Node.js 22+ et les sources officielles **CyDoc 0.2.0 au commit `9837f81`**. Dans ce checkout, exécutez `npm ci` puis `npm run build`. Depuis la racine de CyBinaryLab, définissez `CYDOC_CHECKOUT` vers ce dossier compilé et utilisez les trois commandes `build`, `check` et `verify.mjs` ci-dessus. Le chemin d’exemple doit correspondre à votre extraction réelle. `build` et `check` réécrivent tous deux l’export ; `verify.mjs` le contrôle sans le reconstruire. N’installez pas un paquet homonyme du registre npm.

Modifiez d’abord `manual/en/`, puis traduisez entièrement `manual/fr/`. Conservez les identifiants, ancres, nœuds, ports, parents et destinations du parcours. Actualisez `revision` et, une fois la traduction à jour, `sourceRevision`. Les six pages historiques restent adressables ; seuls le tutoriel `quickstart` et le dépannage `troubleshooting` s’ajoutent. L’intégration MCP et bibliothèque est regroupée, l’aide est séparée et le parcours précédent/suivant est explicite. Les schémas produisent du SVG accessible et seul le module `graph` est activé.

Lisez les quatre guides `ai/` de la révision épinglée. Gardez les consignes IA dans le fichier séparé `DocAI.md`, les notes privées et résultats de vérification dans `internal/`, et les procédures de génération hors du manuel utilisateur. Corrigez les sources puis régénérez, sans modifier les sorties à la main.

Après chaque génération réussie, `build.mjs` installe le modèle source `reader.html` avec les métadonnées de l’application et la feuille locale `assets/reader.css`. Celle-ci maintient le graphe agrandi et la description du nœud lisibles quand sa vue textuelle est ouverte. Le chargement conserve les scripts classiques officiels. L’icône générique de livre conserve l’apparence par défaut en l’absence de logo d’application.

Ouvrez le vrai lecteur `Documentation/Documentation.html` en `file://` et vérifiez les deux langues, l’arbre, les rubriques, la recherche, les parcours, les schémas et les commandes du graphe sur écran large et étroit. Testez Aide/F1 dans l’application cible lorsqu’elle est disponible. Distribuez tout `Documentation/`, y compris `DocData/`, sans les sources ni les dépendances de `.CyDocBuild/`. Les règles CMake et les routes Aide/F1 existantes conservent ce contrat. Aucun serveur web ni GitHub Actions n’est nécessaire.
